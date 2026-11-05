# HELA Engine — තාක්ෂණික සමාලෝචන වාර්තාව

**දිනය:** 2026-10-27  
**සමාලෝචන පදනම:** workspace හි source code, CMake build configuration සහ documentation.  
**සීමාව:** මෙය source code මත පදනම් වූ සමාලෝචනයකි. Build, game run, automated test හෝ performance benchmark ධාවනය කර නැත.

## 1. කෙටි තක්සේරුව

HELA යනු C++20 භාවිත කරන Windows ඉලක්ක කරගත් 3D game engine/editor prototype එකකි. Editor, scene templates, OpenGL renderer, Direct3D 12 code, terrain tools, audio, gameplay systems සහ Jolt Physics වැනි බොහෝ අංග එකතු කර ඇත. ඒ නිසා මෙය සරල demo එකකට වඩා පුළුල් පදනමකි.

දැනට ලොකුම අවදානම් වන්නේ graphics backend එක සැබෑවට මාරු නොවී නම පමණක් මාරුවීම, scene save/load හි දත්ත අහිමි වීම, terrain වෙනස් කළ පසු physics collider එක යාවත්කාලීන නොවීම, memory arena සහ entity ID වල ආරක්ෂක හිඩැස්, සහ build/QA/documentation අසම්පූර්ණ වීමයි. ඒවා විසඳන තුරු production game එකකට විශ්වාසදායක engine එකක් ලෙස තක්සේරු කළ නොහැක.

## 2. දැනට ඇති හොඳ පැති

- **පුළුල් prototype පරාසයක්:** editor viewport, gizmo, scene templates, model/texture loading, terrain paint, audio, combat සහ gameplay code තිබේ.
- **Jolt Physics ඇත්තටම සම්බන්ධ කර ඇත:** CMake හි Jolt v5.6.0 ගෙන එයි. Physics code එක Jolt system, fixed timestep, box/sphere/capsule/plane shapes, heightfield terrain සහ raycast භාවිත කරයි.
- **D3D12 device code තිබේ:** device, swap chain, command list වැනි GPU resource පාලනයක් ක්‍රියාත්මක කිරීමට උත්සාහ කර ඇත.
- **C++20/CMake පදනමක් ඇත:** modules වෙන් කර build එකක් configure කිරීමට ආරම්භක ව්‍යුහය තිබේ.

## 3. ප්‍රධාන අඩුපාඩු

### P1 — Graphics backend තේරීම එකිනෙකට නොගැළපේ

src/main.cpp හි startup එක Direct3D 12 initialize කිරීමට උත්සාහ කර එහි return value එක නොබලා පසුව active API එක OpenGL ලෙස සකසයි. RHIManager.h හි SetActiveAPI() ක්‍රමය enum අගය පමණක් වෙනස් කරන අතර device එකක් initialize කිරීම, වසා දැමීම හෝ වෙනත් backend එකකට මාරු කිරීම සිදු නොකරයි. එබැවින් API නාමය, ක්‍රියාත්මක OpenGL rendering path එක සහ තවමත් තිබිය හැකි D3D12 device එක අතර නොගැළපීමක් ඇතිවිය හැක. Editor menu එකේ Direct3D 12/Vulkan තේරීමත් enum එක වෙනස් කරයි පමණි. Vulkan code එක runtime DLL තිබේදැයි බලන තැන නවතී; සම්පූර්ණ Vulkan renderer එකක් නොවේ. RHIManager.cpp හි fallback GPU තොරතුරු Radeon RX 580 සහ 8170 MB ලෙස ස්ථිරව දමා ඇති බැවින් device එකක් හඳුනා නොගත් විටත් එම සැබෑ නොවන අගයන් පෙන්විය හැක.

**ප්‍රතිඵලය:** UI/log එක පෙන්වන backend එක, GPU තොරතුරු සහ සැබෑ render path එක එකිනෙකට වෙනස් විය හැක.

**යෝජනාව:** startup එකේ backend එක එක් තැනක තෝරන්න. Initialize අසාර්ථක වුවහොත් පැහැදිලි error/fallback එකක් දෙන්න. Backend මාරු කිරීම enum එකක් වෙනස් කිරීමෙන් නොව, අදාළ device/renderer නිවැරදිව සකස් කිරීමෙන් කරන්න.

### P1 — Scene save/load සම්පූර්ණ නැති අතර malformed file එකක් වැරදි ලෙස පිළිගත හැක

src/Scene/SceneSerializer.cpp දැනට tag, active flag, transform සහ mesh/light/interactive දත්තවල කොටසක් පමණක් ලියයි. Rigid body, trigger volume, entity IDs සහ scene gameplay state සුරැකෙන්නේ නැත. Model path එකේ හිස්තැන් තිබුණොත් load කිරීමේදී පළමු වචනය පමණක් කියවෙයි. Load ආරම්භයේ scene එක clear කරන අතර, file එක විවෘත වූ පසු format/version/entity count හෝ parse errors සම්පූර්ණයෙන් validate නොකර සාර්ථක බව කියා ආපසු යා හැක.

**ප්‍රතිඵලය:** scene එක නැවත විවෘත කළ විට component හෝ path දත්ත අහිමි වීමත්, නරක file එකක් නිසා තිබූ scene එක මැකී යාමත් සිදුවිය හැක.

**යෝජනාව:** සියලු අවශ්‍ය components serialize කරන්න; file format එක version කර string escaping/path handling නිවැරදි කරන්න. පළමුව තාවකාලික scene එකකට load කර validate වූ පසු පමණක් පවතින scene එක මාරු කරන්න.

### P1 — Terrain වෙනස් කළ විට Jolt collision යාවත්කාලීන නොවිය හැක

Renderer එක terrain pointer එක Jolt physics වෙත ආරම්භයේදී ලබා දෙයි. PhysicsEngine.cpp හි SetTerrain() එක pointer එක කලින් ලැබුණු pointer එකට සමාන නම් වහාම ආපසු යයි. Terrain එක නැවත generate කිරීම හෝ height scale වෙනස් කිරීම එම object එක තුළම සිදුවන නිසා physics heightfield එක නැවත සෑදෙන්නේ නැත. එවිට පෙනෙන terrain එක සහ collision terrain එක වෙනස් විය හැක. තවද MakeShape() තුළ ColliderShape::Terrain සාමාන්‍ය box fallback එකට යයි; භූමිය සඳහා වෙනම heightfield එක සකසන්නේ SetActiveTerrain() මාර්ගයෙන් පමණි.

**යෝජනාව:** terrain height data වෙනස් වූ විට version/revision counter එකක් හෝ explicit collider rebuild call එකක් යොදා Jolt heightfield එක refresh කරන්න. Terrain collider හා සාමාන්‍ය rigid body shape වෙන්ව පැහැදිලි කරන්න.

### P1 — LinearArena වැරදි alignment අගයකදී බිඳවැටිය හැක

src/Core/MemoryArena.cpp හි Allocate() alignment 0 ද යන්න පරීක්ෂා නොකර modulo කරයි; alignment 0 නම් division-by-zero හැසිරීමක් ඇතිවිය හැක. size + padding සහ offset + size ගණනය කිරීම් overflow පරීක්ෂා නොකරයි. AllocateTyped() raw memory පමණක් ලබාදෙයි; C++ object constructor/destructor කැඳවන්නේ නැත. FrameArena එක runtime frame allocation සඳහා යොදාගන්නා බව README කියුවත්, code එකේ එය Renderer3D::Initialize() තුළ cube vertex data එක වෙන් කිරීමට පමණක් භාවිත වේ; render loop එකේ reset කරනවා පමණි. Runtime allocation-free claim එක code review මඟින් තහවුරු වී නැත.

**යෝජනාව:** alignment සහ size validation, overflow-safe capacity checks, සහ typed object lifecycle එක පැහැදිලිව සකසන්න. README හි “zero memory leaks”/“zero allocations” වැනි ප්‍රකාශ මැනීමකින් තොරව තහවුරු කළ නොහැක.

### P1 — Entity ID නැවත භාවිතය හා සෙවීමේ වේගය

Scene::FindRecord() සෑම ID lookup එකකදීම vector එක පුරා සොයයි. Entity ගණන වැඩි වන විට එම access ක්‍රමයේ වියදම වැඩි වේ. Scene::Clear() ID නැවත 1 සිට පටන් ගනී. Entity handle එක scene pointer සහ ID භාවිත කරන බැවින් Clear() පසු පැරණි handle එකේ ID එක අලුත් entity එකකට ලැබුණොත්, පැරණි handle එක වැරදි entity එකට යොමු විය හැක.

**යෝජනාව:** generation සහිත handle/UUID යොදා stale handle වළක්වන්න. ID එකෙන් record එකට ඉක්මන් map එකක් එක් කරන්න.

### P2 — Physics integration තිබුණත් runtime හැසිරීම තවම තහවුරු කළ යුතුයි

Jolt integration එක සැබෑ වාසියකි. StepSimulation() fixed 1/60 second timestep එකකින් සහ උපරිම substeps 16කින් ධාවනය කරයි. උපරිමය ඉක්මවූ විට ඉතිරි accumulator එක අඩු කර දමන නිසා දිගු frame stall එකකදී simulation time එක ක්‍රීඩාවට සාපේක්ෂව අඩුවිය හැක. Jolt Update() හි ප්‍රතිඵලයත් පරීක්ෂා නොකරයි. මෙය code review එකෙන් පමණක් physics අස්ථාවරයි කියා අදහස් නොවේ; frame-rate, high-speed collision, stacking, terrain rebuild සහ reset/scene reload අවස්ථා runtime test වලින් පරීක්ෂා කළ යුතුය.

**යෝජනාව:** collision regression tests, physics debug visualization සහ දිගු frame stall/terrain edit පරීක්ෂණ එක් කරන්න.

### P2 — Build සහ QA ක්‍රියාවලිය සීමිතයි

CMake GLFW, GLAD සහ Jolt GitHub වෙතින් FetchContent හරහා ලබාගනී; මුල් configure/build එකට network අවශ්‍ය විය හැක. Build එකට Windows API, WinINet සහ D3D12 libraries සෘජුව සම්බන්ධ කර ඇති නිසා දැනට cross-platform build එකක් නොවේ. test_hela.cpp ගොනුවක් තිබුණත් CMake තුළ CTest/test target එකක් ලියාපදිංචි කර නැත.

**යෝජනාව:** reproducible build instructions සහ Windows CI එක් කරන්න. Serializer, arena, terrain physics සඳහා automated tests CMake/CTest වෙත සම්බන්ධ කරන්න. අවශ්‍ය නම් platform/backend build options වෙන් කරන්න.

### P2 — ලේඛන සහ code organization යාවත්කාලීන කළ යුතුයි

README හි “10x throughput” සහ “zero memory leaks” වැනි ප්‍රකාශ benchmark/සනාථ කිරීමකින් සහාය නොදක්වයි. README හි cache-friendly DOD කියා ඇති නමුත් Scene එකේ entity දත්ත vector<EntityRecord> එකක එක් struct එකක් ලෙස ගබඩා කරයි; එය component වෙන් කළ ECS storage එකක් නොවේ. REPORTS.md තවමත් HELA වෙනුවට පැරණි “Agni Engine” triangle demo එක ගැනයි. EditorLayer.cpp ගොනුවේ පේළි 5,000කට වැඩි අතර main.cpp ද පේළි 900කට වැඩිය; මෙතරම් වගකීම් එකතු වූ විට වෙනස්කම් පරීක්ෂා කිරීම සහ නඩත්තු කිරීම අසීරු වේ.

**යෝජනාව:** README සහ reports වත්මන් code එකට ගැළපෙන්න යාවත්කාලීන කරන්න. Editor UI, project management, rendering coordination වැනි වගකීම් කුඩා modules වලට වෙන් කරන්න. කාර්යසාධන ප්‍රකාශ benchmark ප්‍රතිඵල සමඟ පමණක් දක්වන්න.

## 4. ප්‍රමුඛතාගත වැඩ පිළිවෙළ

1. Graphics backend එක initialize/migrate වන ආකාරය සහ backend status පෙන්වීම නිවැරදි කිරීම.
2. Scene serializer එක data-safe සහ versioned කිරීම.
3. Terrain edit/generate/height-scale වෙනස්කම් සමඟ Jolt collider එක refresh කිරීම.
4. Entity handle සහ LinearArena ආරක්ෂාව වැඩි කිරීම.
5. CTest/CI සහ physics/scene persistence regression checks එකතු කිරීම.
6. Documentation සහ performance claims සැබෑ තත්ත්වයට ගැළපීම.

## 5. අවසාන තීරණය

HELA හි feature පරාසය සහ editor prototype එක හොඳ ආරම්භයකි; විශේෂයෙන් Jolt සම්බන්ධ කිරීම සහ terrain/scene tools තිබීම වටිනා පදනමකි. දැන් වැඩි ප්‍රතිලාභ ලැබෙන්නේ තවත් විශේෂාංග එක් කිරීමෙන් නොව, backend තේරීම, save/load විශ්වාසනීයත්වය, terrain-physics synchronization සහ මූලික QA ස්ථාවර කිරීමෙනි. මෙය source review එකක් පමණක් බැවින් runtime stability, build success සහ performance ගැන අවසාන සහතිකයක් මෙයින් ලබා නොදේ.

## 6. පරීක්ෂා කළ ප්‍රධාන ගොනු

- CMakeLists.txt, README.md, REPORTS.md
- src/main.cpp
- src/RHI/RHIManager.h සහ src/RHI/RHIManager.cpp
- src/Core/MemoryArena.h සහ src/Core/MemoryArena.cpp
- src/Scene/Scene.h, src/Scene/Scene.cpp, src/Scene/SceneSerializer.cpp
- src/Physics/PhysicsEngine.h සහ src/Physics/PhysicsEngine.cpp
- src/Renderer/Terrain.h, src/Renderer/Terrain.cpp, src/Renderer/Renderer.cpp
- src/Editor/EditorLayer.cpp


