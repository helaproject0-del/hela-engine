import os, re

with open('tools/package_game.py', 'r', encoding='utf-8') as f:
    text = f.read()

# 1. parse_material_deps
target1 = "def parse_scene_deps(scene_path):"
rep1 = """def parse_material_deps(mat_path):
    path = os.path.join(ROOT, mat_path) if not os.path.isabs(mat_path) else mat_path
    texs = []
    if not os.path.isfile(path):
        return texs
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        for raw in f:
            line = raw.strip()
            m = re.match(r'^(ALBEDO_MAP|NORMAL_MAP|ROUGHNESS_MAP|METALLIC_MAP|AO_MAP|EMISSIVE_MAP|HEIGHT_MAP)\\s+(.+)$', line)
            if m:
                val = m.group(2).strip()
                if val.lower() not in ('none', '0', ''):
                    texs.append(val.replace('\\\\', '/'))
    return texs

def parse_scene_deps(scene_path):"""

if "def parse_material_deps" not in text:
    assert target1 in text, "target1 not found"
    text = text.replace(target1, rep1, 1)

# 2. Update regex in parse_scene_deps
old_regex = r"m = re.match(r'^(MESH_MODEL_PATH|MESH_ALBEDO_TEX|MESH_NORMAL_TEX|SKEL_MODEL_PATH|SCRIPT_PATH)\s+(.+)$', line)"
new_regex = r"m = re.match(r'^(MESH_MODEL_PATH|MESH_ALBEDO_TEX|MESH_NORMAL_TEX|SKEL_MODEL_PATH|SCRIPT_PATH|MESH_MAT_ASSET|DEC_TEXTURE|PARTICLE_TEX)\s+(.+)$', line)"
if old_regex in text:
    text = text.replace(old_regex, new_regex, 1)

# And add material deps expansion
old_dep_add = """            deps.append(val.replace('\\\\', '/'))"""
new_dep_add = """            vclean = val.replace('\\\\', '/')
            deps.append(vclean)
            if key == 'MESH_MAT_ASSET':
                deps.extend(parse_material_deps(vclean))"""
if old_dep_add in text:
    text = text.replace(old_dep_add, new_dep_add, 1)

# 3. Add runtime critical folders
for item in ["'assets/shaders',", "'assets/materials',", "'assets/locales',"]:
    if item not in text:
        text = text.replace("'assets/branding',", f"'assets/branding',\n    {item}")

# 4. Add xenolab bundles in collect_asset_files
for item in ["add('assets/scripts/xenolab')", "add('assets/textures/xenolab')", "add('assets/audio/xenolab')"]:
    if item not in text:
        text = text.replace("add('assets/ui')", f"add('assets/ui')\n    {item}")

# 5. Manifest settings for standalone AAA
old_mf = """        mf.write('PlayIntro=false\\n')
        mf.write('Fullscreen=true\\n')"""
new_mf = """        mf.write('PlayIntro=false\\n')
        mf.write('Fullscreen=false\\n')
        mf.write('ShowMainMenu=false\\n')"""
if old_mf in text:
    text = text.replace(old_mf, new_mf, 1)

# 6. Add batch launcher
old_bat_spot = "print(f'  bundled {copied} files -> {pkg_dir}')"
new_bat_spot = """    exe_pure = args.name.replace(' ', '') + '.exe'
    bat_path = os.path.join(pkg_dir, f'Launch_{args.name.replace(\" \", \"_\")}.bat')
    with open(bat_path, 'w', encoding='utf-8') as bf:
        bf.write('@echo off\\n')
        bf.write('cd /d \"%~dp0\"\\n')
        bf.write(f'echo Launching {args.name}...\\n')
        bf.write(f'start \"\" \"%~dp0{exe_pure}\"\\n')

    # Also emit game.cfg as fallback
    shutil.copy2(os.path.join(pkg_dir, 'game.manifest'), os.path.join(pkg_dir, 'game.cfg'))

    print(f'  bundled {copied} files -> {pkg_dir}')"""
if "Launch_" not in text:
    text = text.replace(old_bat_spot, new_bat_spot, 1)

with open('tools/package_game.py', 'w', encoding='utf-8') as f:
    f.write(text)

print('Updated tools/package_game.py successfully!')
