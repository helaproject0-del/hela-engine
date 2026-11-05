# HELA Engine — සම්පූර්ණ තාක්ෂණික සමාලෝචනය

**සමාලෝචන දිනය:** 2026-10-31
**කේත අනුවාදය:** `0634a52` — *"Implement Physics Engine, Heightmap Terrain, Skeletal Animation and fix scene lighting & colors"*
**විෂය පථය:** `src/`, `tests/`, `CMakeLists.txt`, `assets/`, git ඉතිහාසය සහ ලේඛන
**ක්‍රමවේදය:** මූලාශ්‍ර කේත කියවීම, `ctest` ධාවනය, git ඉතිහාසය පරීක්ෂාව

---

## 0. කළඹේ හැඳින්වීම

HELA Engine යනු C++17 සහ OpenGL 3.3 මත ගොඩනැගුණු, Windows සඳහා පමණක් සැලසුම් කළ, කුඩා පරිමාණයේ game engine එකකි. එය ප්‍රධාන වශයෙන් පහත කොටස් වලින් සමන්විතය:

| කොටස | තාක්ෂණය | තත්ත්වය |
|---|---|---|
| Rendering | OpenGL 3.3, PBR (Cook-Torrance GGX), ACES tonemap, PCSS shadows, SSAO, SSR | ක්‍රියාකාරී |
| Physics | Jolt Physics v5.6, CharacterVirtual, heightfield | ක්‍රියාකාරී |
| Scripting | Lua 5.x, sandboxed | ක්‍රියාකාරී |
| Scene | Entity-Component (generation-safe handles), custom text serializer | ක්‍රියාකාරී |
| Editor | Dear ImGui, 8,241 පේළි | ක්‍රියාකාරී |
| Audio | miniaudio | ක්‍රියාකාරී |
| AI / Assets | Gemini API, Poly Haven API | ක්‍රියාකාරී (අස්ථිර) |
| Platform | Windows only (`wininet`, `-mwindows`, D3D12 headers) | සීමිත |

ව්‍යාපෘතියේ ප්‍රධාන ගොනු: `src/main.cpp` (1,531 පේළි), `src/Editor/EditorLayer.cpp` (8,241 පේළි), `src/Scene/SceneSerializer.cpp` (643 පේළි). මුළු මූලාශ්‍ර ගොනු 155ක් පමණ වන අතර (~11 MB), ඉන් විශාල කොටසක් `src/Vendor/` යටතේ ඇති තෙවන පාර්ශ්ව පුස්තකාල (ImGui, miniaudio, GLFW, Jolt, Lua) වේ.

**පරීක්ෂණ තත්ත්වය:** `ctest --test-dir build --output-on-failure` → **6/6 සාර්ථක** (HelaArena, HelaEntity, HelaSerializer, HelaScripting, HelaPhysics, HelaMath), ධාවන කාලය ~0.7 s.

---

## 1. ක්ෂණික සාරාංශය

| කාණ්ඩය | ගණන | තත්ත්වය |
|---|---|---|
| **P0 — ක්ෂණික ආරක්ෂක අවදානම** | 2 | නිෂ්පාදනයට යැවිය නොහැක |
| **P1 — දත්ත හා ස්ථාවරත්වය** | 5 | භාවිතයේදී දත්ත නැතිවීම/කඩාවැටීම |
| **P2 — නිරවද්‍යතාව, කාර්යක්ෂමතාව, UX** | 5 | දිගුකාලීන ණය |
| **හොඳ පැති** | 6 | සැබෑ ඉංජිනේරු වටිනාකමක් ඇත |

**පොදු තීරණය:** මෙය **ආකර්ෂණීය තාක්ෂණික demo එකක්** මිස නිෂ්පාදන-සූදානම් engine එකක් නොවේ. Rendering සහ Physics කොටස් සැබවින්ම හොඳ මට්ටමක ඇත; නමුත් **ආරක්ෂාව, thread-safety, දත්ත ස්ථාවරත්වය සහ repository සෞඛ්‍යය** යන කරුණු වලින් බරපතල ලෙස පසුබටය. පහත P0 සහ P1 අයිතම නිවැරදි නොකර මෙය බෙදාහැරීම අනුමත කළ නොහැක.

---

## 2. යහපත් පැති (සැබවින්ම ඇති දේ)

### 2.1 Jolt Physics ඒකාබද්ධ කිරීම
`src/Physics/PhysicsEngine.cpp` තුළ Jolt v5.6 නිවැරදිව භාවිතා කර ඇත:
- `CharacterVirtual` මගින් player චලනය සහ step-up/slope අත්හදා බැලීම
- heightfield collider මගින් terrain භෞතිකත්වය
- raycast සහ shape-cast API
- `std::thread::hardware_concurrency()` මත පදනම්ව job system thread ගණන

මෙය සැබෑ, ක්‍රියාකාරී භෞතික එන්ජිමක් මිස "fake physics" එකක් නොවේ.

### 2.2 Rendering shader ගුණාත්මකභාවය
`src/Renderer/Renderer.cpp` හි PBR shader එකේ:
- Cook-Torrance GGX specular + Smith geometry + Schlick Fresnel
- ACES filmic tonemapping
- 3-cascade PCSS soft shadows (fixed 4.8 m / 14.5 m splits)
- SSAO සහ SSR passes

මේවා engine framework එකකට තරම් සැබෑ ගැඹුරක් ඇති ක්‍රියාත්මක කිරීම් වේ.

### 2.3 Generation-safe entity handles
`Entity` class එකේ `m_ID` + `m_Generation` යුගලය `Scene::m_Generation` සමඟ සසඳා, entity එකක් delete වී එම ID නැවත භාවිතා වූ විට පැරණි handle එකක් වැරදි entity එකකට යොමු නොවන ලෙස ආරක්ෂා කර ඇත. මෙය game engine design එකක නිවැරදි රටාවකි.

### 2.4 Atomic scene save + backup restore
`SceneSerializer::Save` තාවකාලික ගොනුවකට ලියා පසුව rename කරන ආකාරයට සකසා ඇති අතර, load අසාර්ථක වූ විට පෙර entity ලැයිස්තුව නැවත පිහිටුවයි. Serializer අනුවාදය `v2` දක්වා උසස් කර ඇත.

### 2.5 Lua sandbox
`src/Scripting/ScriptEngine.cpp` හි `io`, `os`, `package`, `debug` පුස්තකාල ඉවත් කර ඇත. මෙය script එකකට ගොනු පද්ධතියට හෝ OS commands වලට ප්‍රවේශ වීම වළක්වයි.

### 2.6 පරීක්ෂණ යටිතල පහසුකම
`tests/HelaTests.cpp` සහ CMake හි `add_test` 6ක් ඇත. කලින් සමාලෝචනයේ දැක්වූ "පරීක්ෂණ නැත" ගැටලුව විසඳා ඇත.

---

## 3. P0 — ක්ෂණිකව නිවැරදි කළ යුතු ආරක්ෂක ගැටලු

### 3.1 🔴 Git එකට commit කර ඇති Gemini API key එකක්

**සාක්ෂි:**
```
$ git ls-files assets/config/
assets/config/gemini_api_key.txt

$ git log --oneline assets/config/gemini_api_key.txt
9ed913a feat(templates): implement Unreal Engine 5 style project templates ...
```

ගොනුවේ ඇත්තේ අක්ෂර 53ක key එකක් වන අතර එය `AQ.Ab…` යන prefix එකෙන් ආරම්භ වේ. `.gitignore` හි පසුව `assets/config/gemini_api_key.txt` එකතු කර ඇත, නමුත් **`.gitignore` කලින් commit කර ඇති ගොනු untrack නොකරයි.** එනම් key එක සම්පූර්ණ git ඉතිහාසය තුළම ඇත.

**අවදානම:** මෙම repository එක clone කරන ඕනෑම අයෙකුට key එක ලබාගත හැක. Public repo එකක් නම්, key එක දැනටමත් හමාරයි.

**නිවැරදි කිරීම:**
```powershell
# 1. key එක Gemini Console එකේදී වහාම revoke කර අලුත් එකක් සාදන්න
# 2. tracking ඉවත් කරන්න (ගොනුව තැටියේ තබාගෙන)
git rm --cached assets/config/gemini_api_key.txt
git commit -m "chore: untrack API key"

# 3. ඉතිහාසයෙන් සම්පූර්ණයෙන්ම ඉවත් කිරීම (force-push අවශ්‍ය වේ)
#    git filter-repo --path assets/config/gemini_api_key.txt --invert-paths
```
තවද code එක **පරිසර විචල්‍යයකින්** හෝ user-level config ගොනුවකින් key එක කියවන ලෙස වෙනස් කරන්න; repo එක තුළ කිසිදා key එකක් තබන්න එපා.

### 3.2 🔴 TLS සත්‍යාපනය සම්පූර්ණයෙන්ම අක්‍රීය කර ඇත

**සාක්ෂි:** `src/Network/HttpUtility.h:79-80`
```cpp
DWORD secFlags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_REVOCATION |
                 SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID;
```

මෙයින් අදහස් වන්නේ:
- වැරදි හෝ ව්‍යාජ CA එකකින් අත්සන් කළ සහතික පිළිගැනේ
- කල් ඉකුත් වූ සහතික පිළිගැනේ
- වැරදි hostname එකකට අයත් සහතික පිළිගැනේ
- revocation තත්ත්වය පරීක්ෂා නොකෙරේ

එනම් **man-in-the-middle ප්‍රහාරයක් සම්පූර්ණයෙන්ම හැකි ය.** මෙය Gemini API key එක සහ සියලුම AI prompt/response දත්ත හෙළිදරව් විය හැකි තත්ත්වයකි.

**අමතරව:** Gemini key එක **URL query string** එක තුළ යවනු ලැබේ (`?key=...`). එය proxy logs, server logs, සහ browser history වල සටහන් විය හැක. `x-goog-api-key` header එක භාවිතා කරන්න.

**නිවැරදි කිරීම:** `secFlags` හි `IGNORE_*` flags සියල්ල ඉවත් කර `SECURITY_FLAG_IGNORE_UNKNOWN_CA` පමණක්වත් නොතබන්න. සත්‍යාපනය සම්පූර්ණයෙන්ම සක්‍රීය කරන්න. Key එක header එකකට මාරු කරන්න.

---

## 4. P1 — දත්ත නැතිවීම හෝ කඩාවැටීම ඇති කළ හැකි ගැටලු

### 4.1 🟠 Detached threads `this` සහ reference capture කරයි → use-after-free

**සාක්ෂි:**
- `src/Network/HttpUtility.h:158`, `:168` — `std::thread([url, callback]() { ... }).detach();`
- `src/Asset/PolyHavenBridge.cpp:268` — `std::thread([this, &asset, &scene, ...]() { ... }).detach();`

`detach()` කළ thread එකක් engine shutdown එකේදී join නොකෙරේ. `PolyHavenBridge` instance එක විනාශ වූ පසුත්, හෝ `asset`/`scene` reference අවසන් වූ පසුත් thread එක දිගටම ධාවනය වී **dangling pointer** හරහා memory කියවීම/ලිවීම කරයි. මෙය intermittent crash එකක් ලෙස පමණක් පෙනෙන නිසා debug කිරීම ඉතා අපහසු ය.

**තවත් ගැටලු:** worker thread එකෙන් `m_IsGenerating`, `m_LastRawResponse` සහ Poly Haven catalog (`RefreshFromApi` → `ParseLiveModelsJson`) mutate කරයි. මේවා සඳහා `std::mutex`, `std::atomic`, හෝ job queue එකක් නොමැත. UI thread එක එකම වේලාවේ කියවන විට **data race** (C++ standard අනුව UB) ඇති වේ.

**නිවැරදි කිරීම:**
1. `std::jthread` හෝ thread handle එකක් තබා shutdown එකේදී join කරන්න
2. හෝ එකම worker thread එකක් සහිත job queue එකක් සාදන්න
3. සියලු cross-thread state සඳහා `std::mutex` හෝ `std::atomic` භාවිතා කරන්න
4. Callback එක main thread එකට post කරන්න (main-thread dispatch queue)

### 4.2 🟠 Scene load අසාර්ථක වූ විට scene එක අස්ථිර තත්ත්වයක තැබේ

**සාක්ෂි:** `src/Scene/SceneSerializer.cpp:232-234`
```cpp
const std::vector<EntityRecord> backupEntities = scene.GetEntities();
auto restoreBackup = [&]() { scene.GetEntities() = backupEntities; };
```

`restoreBackup()` ප්‍රතිස්ථාපනය කරන්නේ **entity vector එක පමණි.** එය ප්‍රතිස්ථාපනය නොකරන දේවල්:
- `scene.m_NextEntityID` — load අතරතුර වැඩි වී ඇති අගය එලෙසම පවතී
- scene settings (ambient color, skybox, fog, gravity, etc.)
- `m_Generation` — load අතරතුර වැඩි වී ඇති අගය
- selection state, undo stack

**ප්‍රතිඵලය:** load එකක් අසාර්ථක වූ පසු scene එක "පැරණි entities + අලුත් next-ID" මිශ්‍රණයක් බවට පත් වේ. පසුව සාදන entity එකකට පැරණි ID එකක් ලැබිය හැක.

**තවත් බරපතල කරුණක්:** `Scene::Clear()` (`src/Scene/Scene.cpp:634-637`) `m_NextEntityID = 1` ලෙස reset කර `m_Generation` වැඩි කරයි. Load එකක් අතරතුර scene එක clear වූ විට, backup entity ලැයිස්තුව නැවත පිහිටුවීමේදී ඒවායේ ID පවතින අලුත් entities සමඟ **ගැටෙන** (collide) අවස්ථා ඇත.

**නිවැරදි කිවීම:** Load එක ආරම්භයේදී **සම්පූර්ණ scene state snapshot** එකක් (entities + next ID + settings + generation) ගන්න, සහ අසාර්ථක වූ විට එය සම්පූර්ණයෙන්ම ප්‍රතිස්ථාපනය කරන්න. හෝ වඩා හොඳ ක්‍රමය: තාවකාලික `Scene` එකකට load කර, සාර්ථක වූ පසු පමණක් swap කරන්න.

### 4.3 🟠 Serializer එකේ ගොඩක් component fields ලියා නොගනී

`SceneSerializer.cpp` පරීක්ෂා කිරීමේදී පහත fields **save නොවන** බව තහවුරු විය:

| Component | ලියා නොගන්නා field |
|---|---|
| `ColliderComponent` | `AlignBottom` |
| `PointLightComponent` | `FlickerSpeed` |
| `InteractiveComponent` | `DestroyOnInteract`, `IsCarried` |
| `MeshComponent` | `CastsShadow`, `SocketOffsetScale` |
| `TriggerVolumeComponent` | `HasTriggered`, `CooldownTimer` |
| `RigidBodyComponent` | `LinearVelocity` |
| `SkeletalMeshComponent` | `ActiveClipName`, `CurrentTime` |
| සියලුම components | `Enabled` (පොදු flag එක) |

**ප්‍රතිඵලය:** scene එක save → load කළ පසු ලයිට් එකක flicker වේගය, mesh එකක shadow casting, හෝ trigger එකක cooldown තත්ත්වය වැනි දේ නැති වේ. පරිශීලකයාට "මගේ වැඩේ නැති වුණා" ලෙස පෙනෙන නමුත් crash එකක් නොවන නිසා හඳුනාගැනීම අපහසු ය.

**අමතරව:** strings `"none"` sentinel එකක් ලෙස ලියා ඇත. ඇත්තටම `"none"` නම් ගොනු මාර්ගයක් තිබේ නම් එය නැති වේ. Escaping නොමැති නිසා newline සහිත string එකක් format එක කඩයි.

**කාර්යක්ෂමතාව:** load එකේදී token එකකට එකක් `rec()` ලෙස රේඛීය සෙවීමක් (linear search) සිදු වේ. N entities සහ T tokens සඳහා O(N·T) — entities 1,000ක් සහිත scene එකක් load කිරීම සැලකිය යුතු ලෙස මන්දගාමී වේ.

**නිවැරදි කිවීම:** සියලු fields සඳහා round-trip tests ලියන්න (`save → load → compare`). Strings සඳහා length-prefixed හෝ escaped encoding එකක් භාවිතා කරන්න. Load එකේදී ID→record hash map එකක් තබන්න.

### 4.4 🟠 Terrain, Scene එකේ කොටසක් නොවේ

**සාක්ෂි:** `src/Renderer/Renderer.h:167` — `std::unique_ptr<Terrain> m_Terrain;`

Terrain එක **Renderer3D** එකට සතු වන අතර `Scene` එකට හෝ `.hela` scene ගොනුවට කිසිසේත් සම්බන්ධ නොවේ. ප්‍රතිඵල:

- **එකම terrain එක සියලුම levels සඳහා.** level එකක් මාරු කළත් terrain එක එලෙසම පවතී.
- **Generate කළ heights save නොවේ.** `EditorLayer.cpp:3805` හි `scene->GetCurrentScenePath() + ".terrainpaint"` ලෙස **paint layer පමණක්** sidecar ගොනුවකට ලියැවේ. Heightmap එක නැති වේ.
- **Terrain height-scale slider එක drag කරන විට සෑම frame එකකම** ~16,000 vertex mesh එකක් නැවත ගොඩනැගේ. මෙය editor එකේ දැඩි ලැග් එකක් ඇති කරයි.
- Physics heightfield එක revision-based rebuild එකක් භාවිතා කරන නිසා එය නිවැරදි ය, නමුත් terrain data scene එකේ නොමැති නිසා persistence ගැටලුව විසඳෙන්නේ නැත.

**නිවැරදි කිවීම:** Terrain එක `Scene` එකේ component එකක් හෝ scene-level resource එකක් කරන්න. Heightmap එක `.hela` ගොනුවට හෝ එයට සම්බන්ධ `.hterrain` ගොනුවකට ලියන්න. Slider එකේදී rebuild එක debounce කරන්න (උදා: `ImGui::IsItemDeactivatedAfterEdit()`).

### 4.5 🟠 Lua script එකකට කාල සීමාවක් නැත

**සාක්ෂි:** `ScriptEngine.cpp` හි `lua_pcall` භාවිතා කරන නමුත් `lua_sethook` හෝ instruction count limit එකක් නොමැත.

```lua
while true do end
```

මෙවැනි script එකක් engine එක **සදාකාලිකව freeze** කරයි. `Esc` එකෙන්වත් ගැලවිය නොහැක. මෙය sandbox එකේ `io`/`os` ඉවත් කළත් විසඳෙන්නේ නැත — මෙය **resource exhaustion** ගැටලුවකි.

**අමතරව:** `savegame.dat` යනු **ගෝලීය (global), plaintext `key=value`** ගොනුවකි (`ScriptEngine.cpp:897`). Namespacing නොමැති නිසා levels දෙකක් එකම key එක භාවිතා කළ විට එකිනෙකාගේ දත්ත විනාශ කරයි. Escaping නොමැති නිසා `=` හෝ newline සහිත value එකක් format එක කඩයි. Save එකක් නැති වූ විට crash එකක් විය හැක.

**නිවැරදි කිවීම:** `lua_sethook` සමඟ instruction-count hook එකක් (උදා: සෑම 10,000 instructions වලට වරක්) සහ frame-time budget එකක් දෙන්න. Save data JSON එකකට හෝ scene-specific path එකකට (`saves/<slot>/<level>.json`) මාරු කරන්න.

### 4.6 🟠 Repository සෞඛ්‍යය

| මිනුම | අගය | ගැටලුව |
|---|---|---|
| `.git` ප්‍රමාණය | **714 MB** | clone කිරීම මන්දගාමී |
| `assets/` ප්‍රමාණය | **683 MB** | models පමණක් 628 MB |
| Tracked `build/` ගොනු | **121** | build artifacts version control එකේ |
| Tracked මුළු ගොනු | 465 | ඉන් ~26% build artifacts |
| Uncommitted වෙනස්කම් | **122** | විශාල uncommitted වැඩ ගොඩ |
| Root `HelaEngine.exe` | 7.1 MB | `build/HelaEngine.exe` හි පිටපතක් |

`build/` ගොනු track කිරීම නිසා සෑම commit එකකම diff එක අපැහැදිලි වේ, merge conflicts ඇති වේ, සහ repository එක අනවශ්‍ය ලෙස විශාල වේ. Root හි ඇති `.exe` එක commit කර ඇත්නම් එය ද ඉවත් කළ යුතු ය.

**නිවැරදි කිවීම:**
```powershell
git rm -r --cached build
git rm --cached HelaEngine.exe
# .gitignore එකට: build/, *.exe, *.pdb, *.obj
```
Models සඳහා Git LFS හෝ බාහිර asset server එකක් භාවිතා කරන්න. ඉතිහාසයේ ඇති විශාල ගොනු `git filter-repo` මගින් ඉවත් කරන්න.

---

## 5. P2 — නිරවද්‍යතාව, කාර්යක්ෂමතාව සහ UX

### 5.1 Collision නිරවද්‍යතාව

**`std::tolower` සහ signed char:** `src/Scene/Scene.cpp:331`
```cpp
for (char& c : lowerTag) c = static_cast<char>(std::tolower(c));
```
`char` සාමාන්‍යයෙන් signed වන අතර, non-ASCII byte එකක් (උදා: UTF-8 Sinhala tag) `tolower` වෙත යැවීම **undefined behavior** ය. `static_cast<unsigned char>(c)` ලෙස cast කළ යුතු ය.

**Substring tag heuristics:** `Scene.cpp:332-335` හි tag එකේ `"blade"`, `"light"` වැනි උපවාක්‍ය තිබේ නම් collider එක ඉවත් කරයි. එනම් "Headlight", "Daylight", "Blade Runner Poster" වැනි නම් සහිත ඕනෑම entity එකකට collision නැත. මෙය නිශ්චිත flag එකක් (`ColliderComponent::Enabled` හෝ `IsWalkable`) විය යුතු ය.

**Rotation නොසලකයි:** `GetActiveColliders` AABB පමණක් භාවිතා කරන අතර entity එකේ rotation එක සැලකිල්ලට නොගනී. 45° කරකවා ඇති බෝක්සයක් සඳහා collision එක වැරදි වේ.

**Parented entities:** `GetActiveColliders` parented entity සඳහා position එක පමණක් update කරයි; scale සහ rotation නොසලකයි.

**`DestroyEntity` තුළ O(n²):** `DestroyEntity` loop එක තුළ `GetWorldPosition` එකක් ඇති අතර එය සෑම child එකකටම සෙවීමක් කරයි.

### 5.2 Physics සහ performance

**`SyncSceneColliders`:** ඕනෑම AABB එකක් වෙනස් වූ විට **සියලු** static bodies විනාශ කර නැවත ගොඩනගයි. Scene එකේ static colliders 500ක් තිබේ නම්, එක් ලයිට් එකක් චලනය වූ විට 500 bodies rebuild වේ.

**Binary search:** `FindRecordImpl` sorted IDs මත රඳා පවතී. Entity එකක් delete වී අලුත් එකක් එකතු වූ විට sort ක්‍රමය කැඩුණොත් සෙවීම වැරදි ප්‍රතිඵල දෙයි. මෙය `std::unordered_map` එකකින් විසඳිය හැක.

### 5.3 Editor UX

- **Unsaved changes prompt එකක් නැත.** Exit එකේදී හෝ level switch එකේදී වෙනස්කම් නැති වේ. Autosave එකක් නැත.
- **API key එක සෑම keystroke එකකදීම තැටියට ලියැවේ.** ImGui password field එකේ `InputText` callback එකේදී file write එකක් සිදු වේ. මෙය I/O අනවශ්‍ය ලෙස වැඩි කරයි.
- **Dead code:** `main.cpp` හි async GL context init branch එකක් ඇත; API එක සැමවිටම OpenGL නිසා එය කිසිදා ධාවනය නොවේ.
- **Log එකේ වැරදි තොරතුරු:** log එක "OpenGL 4.5" ලෙස සඳහන් කරන නමුත් context එක 3.3 වේ.
- **ගොනු විශාලත්වය:** `EditorLayer.cpp` පේළි 8,241ක්. තනි ගොනුවකට වඩා වගකීම් වෙන් කළ යුතු ය (panels, gizmos, terrain tools, asset browser).

### 5.4 ලේඛන සහ ප්‍රකාශ

`README.md` හි ඇති ප්‍රකාශ:
- *"Zero Garbage Collection ... Zero memory leaks"* — arena allocator එකක් තිබීම leaks නොමැති බව ඔප්පු නොකරයි. `new`/`delete` සහ `std::vector` තවමත් භාවිතා වේ.
- *"Data-Oriented Design ... 10x throughput"* — මෙය සත්‍යාපනය කරන benchmark එකක් repo එකේ නොමැත.
- *"Zero-Bloatware"* — vendor කේත දහස් ගණනක් සහ 683 MB assets සමඟ.
- *"Unreal Engine 5 style"* — UE5 ට සමාන නොවන, forward renderer එකක් මත fake GI සහිත පද්ධතියකි.
- *"Lumen", "volumetric"* — මේවා සැබෑ Lumen/volumetrics නොවේ; marketing naming පමණි.

`REPORTS.md` තවමත් පැරණි "Agni Engine" ගැන ය. එය යාවත්කාලීන කළ යුතු ය.

**සීමා:** Point lights උපරිම 8ක් (`uniform PointLight uPointLights[8]`), point-light shadows නැත, cascade splits 4.8 m / 14.5 m ලෙස ස්ථිර ය.

### 5.5 පරීක්ෂණ සහ CI

`tests/HelaTests.cpp` ආවරණය කරන්නේ arena, entity, serializer, scripting, physics, math පමණි. **ආවරණය නොවන දේ:**
- Rendering (shader compile, draw calls)
- Editor (panels, gizmo, terrain tools)
- Audio
- Network / AI (Gemini, Poly Haven)
- Terrain persistence
- Project templates
- Performance regression

CI එකක් නැත. Build එකට network අවශ්‍ය වේ (`FetchContent` මගින් GLFW, GLAD, Jolt, Lua බාගැනේ). Windows-only (`wininet`, `ws2_32`, `comdlg32`, `-mwindows`, D3D12 headers).

---

## 6. ප්‍රමුඛතා ලැයිස්තුව

| # | කාර්යය | ප්‍රමුඛතාව | ඇස්තමේන්තුව | බලපෑම |
|---|---|---|---|---|
| 1 | Gemini key revoke + untrack + history purge | **P0** | පැය 1 | ආරක්ෂාව |
| 2 | TLS සත්‍යාපනය සක්‍රීය කිරීම, key header එකට | **P0** | පැය 2 | ආරක්ෂාව |
| 3 | Detached threads join කළ හැකි ඒවා බවට පත් කිරීම | **P1** | දින 1-2 | ස්ථාවරත්වය |
| 4 | Thread-shared state සඳහා mutex/atomic | **P1** | දින 1 | ස්ථාවරත්වය |
| 5 | Load failure snapshot සම්පූර්ණ කිරීම | **P1** | පැය 4 | දත්ත ආරක්ෂාව |
| 6 | නැති component fields serialize කිරීම + round-trip tests | **P1** | දින 2-3 | දත්ත ආරක්ෂාව |
| 7 | Terrain Scene එකට ගෙනඑම + heightmap persistence | **P1** | දින 3-5 | නිරවද්‍යතාව |
| 8 | Lua instruction limit + savegame namespacing | **P1** | දින 1 | ස්ථාවරත්වය |
| 9 | `build/`, `.exe` untrack + LFS | **P1** | පැය 2 | repo සෞඛ්‍යය |
| 10 | Collision flags නිවැරදි කිරීම, rotation සහ scale | **P2** | දින 2 | නිරවද්‍යතාව |
| 11 | SyncSceneColliders incremental කිරීම | **P2** | දින 2 | කාර්යක්ෂමතාව |
| 12 | Unsaved-changes prompt + autosave | **P2** | පැය 4 | UX |
| 13 | README/REPORTS ලේඛන නිවැරදි කිරීම | **P2** | පැය 2 | විශ්වාසය |
| 14 | Rendering/editor/terrain tests + CI | **P2** | දින 3-5 | ගුණාත්මකභාවය |
| 15 | EditorLayer.cpp කොටස් කිරීම | **P2** | දින 3 | නඩත්තුව |

---

## 7. අවසාන තීරණය

HELA Engine හි **තාක්ෂණික පදනම ශක්තිමත් ය**: Jolt ඒකාබද්ධ කිරීම, PBR rendering, generation-safe handles, සහ atomic save ක්‍රියාත්මක කිරීම් සැබෑ ඉංජිනේරු වැඩකි. පෙර සමාලෝචනයේ දැක්වූ බොහෝ ගැටලු (D3D12 probe, arena overflow, entity handle collisions, serializer atomicity) **දැනටමත් විසඳා ඇත.** එය ප්‍රගතියකි.

නමුත් දැන් ඉතිරිව ඇති ගැටලු **වෙනස් ස්වභාවයක්** ගනී:

1. **ආරක්ෂාව** — commit කර ඇති API key එකක් සහ සම්පූර්ණයෙන්ම අක්‍රීය TLS. මේවා නිෂ්පාදනයට යැවීමට නොහැකි තත්ත්වයකි.
2. **Thread-safety** — detached threads සහ synchronization නොමැති shared state. මේවා දුර්ලභ, පුනරුත්පාදනය කළ නොහැකි crash ලෙස පෙනෙයි.
3. **දත්ත ස්ථාවරත්වය** — save/load round-trip එකේ fields නැති වීම සහ load failure එකේදී අස්ථිර තත්ත්වය. පරිශීලකයාට වඩාත්ම හානිකර දේ මෙය ය.
4. **Repository සෞඛ්‍යය** — 714 MB `.git`, 121 tracked build files, 122 uncommitted වෙනස්කම්.

**නිර්දේශය:** මෙය **තාක්ෂණික demo / portfolio project** එකක් ලෙස ඉදිරිපත් කිරීම සුදුසු ය. නමුත් "game engine" එකක් ලෙස ප්‍රසිද්ධ කිරීමට පෙර **P0 දෙක සහ P1 අයිතම 3-9** අවම වශයෙන් නිම කළ යුතු ය. එම කාර්යයන් සති 2-3ක පමණ වැඩකි. ඉන් පසු මෙය සැබෑ, භාවිතයට සුදුසු engine එකක් බවට පත් විය හැක.

**ශ්‍රේණිය:**
- තාක්ෂණික අදහස් හා rendering/physics: **B+**
- ආරක්ෂාව: **F**
- Thread-safety: **D**
- දත්ත ස්ථාවරත්වය: **C-**
- Repository සෞඛ්‍යය: **D**
- ලේඛන නිරවද්‍යතාව: **D+**

**සමස්ත: C** — ශක්තිමත් අත්තිවාරමක් මත බරපතල නඩත්තු ණයක්.

---

*මෙම සමාලෝචනය `0634a52` commit එකේ මූලාශ්‍රය මත පදනම් විය. API key එකේ අගය මෙහි හෝ වෙනත් තැනක ප්‍රකාශ නොකරන ලදී.*
