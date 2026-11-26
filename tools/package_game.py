"""Package a Hela Engine game into a self-contained, distributable folder.

Traces asset dependencies from the .hela scene (model paths, textures, scripts,
skeletal animations) and bundles them with the engine runtime + its hardcoded
startup assets, emitting a redistributable folder identical to what a player
needs to download and run.

Usage:
    python tools/package_game.py --name "Yaksha Hollow" --scene assets/scenes/yaksha_hollow.hela --out dist_package
    python tools/package_game.py --list-deps assets/scenes/yaksha_hollow.hela
    python tools/package_game.py ... --mode full   # everything except secrets (engine-grade bundle)
    python tools/package_game.py ... --zip
"""
import argparse, json, os, re, shutil, subprocess, sys, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNTIME_CRITICAL = [
    # Motion-matching dataset + player mesh (Character::Init loads these directly)
    'assets/motion/motorica.emp',
    'assets/models/player/ue5_manny/manny.emm',
    'assets/models/player/ue5_manny/textures',
    'assets/models/manny.emm',            # legacy fallback used when ue5_manny/manny.emm is absent
    'assets/textures/manny',              # PBR maps for the UE4 mannequin body parts
    # Hardcoded startup models (Character::Init / BattleRoyaleSystem)
    'assets/models/ue4_mannequin',
    'assets/models/weapons',
    # MotionMatching scans this directory at init; the empty-dir guard is intentional
    'assets/animations/mocap_ue5',
    'assets/animations/quaternius',       # FBX fallback player + NPC animation source
    # UI / audio / input configuration
    'assets/audio',
    'assets/fonts',
    'assets/branding',
    'assets/locales',
    'assets/materials',
    'assets/shaders',
    'assets/config/third_person.cfg',
]

def parse_material_deps(mat_path):
    path = os.path.join(ROOT, mat_path) if not os.path.isabs(mat_path) else mat_path
    texs = []
    if not os.path.isfile(path):
        return texs
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        for raw in f:
            line = raw.strip()
            m = re.match(r'^(ALBEDO_MAP|NORMAL_MAP|ROUGHNESS_MAP|METALLIC_MAP|AO_MAP|EMISSIVE_MAP|HEIGHT_MAP)\s+(.+)$', line)
            if m:
                val = m.group(2).strip()
                if val.lower() not in ('none', '0', ''):
                    texs.append(val.replace('\\', '/'))
    return texs

def parse_scene_deps(scene_path):
    path = os.path.join(ROOT, scene_path) if not os.path.isabs(scene_path) else scene_path
    deps = []
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        for raw in f:
            line = raw.strip()
            m = re.match(
                r'^(MESH_MODEL_PATH|MESH_ALBEDO_TEX|MESH_NORMAL_TEX|SKEL_MODEL_PATH|SCRIPT_PATH|'
                r'MESH_MAT_ASSET|DEC_TEXTURE|PARTICLE_TEX|UI_CANVAS_PATH|CANVAS_ASSET_PATH|'
                r'TARGET_LEVEL|AUDIO_PATH|SKYBOX_PATH)\s+(.+)$',
                line,
            )
            if not m:
                continue
            key, val = m.group(1), m.group(2).strip()
            if val.lower() in ('none', '0'):
                continue
            vclean = val.replace('\\', '/')
            deps.append(vclean)
            if key == 'MESH_MAT_ASSET':
                deps.extend(parse_material_deps(vclean))
    return deps


ASSET_REF_RE = re.compile(r'assets/[A-Za-z0-9_./\-]+\.[A-Za-z0-9_]+')


def scan_text_asset_refs(file_path):
    """Scan a .lua, .hela_ui, .hela_seq, .hela_dlg, or .hela_quest file for assets/... references."""
    refs = []
    if not os.path.isfile(file_path):
        return refs
    with open(file_path, 'r', encoding='utf-8', errors='ignore') as f:
        text = f.read()
    for match in ASSET_REF_RE.findall(text):
        refs.append(match.replace('\\', '/'))
    return refs

def gltf_deps(gltf_path):
    """Resolve external buffer & image URIs referenced by a .gltf (relative to its folder)."""
    out = []
    with open(gltf_path, 'r', encoding='utf-8', errors='ignore') as f:
        try:
            g = json.load(f)
        except json.JSONDecodeError:
            return out
    base = os.path.dirname(gltf_path)
    def keep(uri):
        if not uri or uri.startswith('data:'):
            return None
        uri = uri.split('#')[0]
        if not uri:
            return None
        return os.path.normpath(os.path.join(base, uri.replace('\\', '/')))
    for buf in g.get('buffers', []):
        p = keep(buf.get('uri'))
        if p: out.append(p)
    for img in g.get('images', []):
        p = keep(img.get('uri'))
        if p: out.append(p)
    return out

def collect_asset_files(deps, scene_rel, include_demo_assets=False):
    wanted = dict()   # relative-to-ROOT -> abs
    scanned = set()
    def add(p, warn_missing=True):
        if not p:
            return
        p = p.replace('\\', '/')
        abs_p = p if os.path.isabs(p) else os.path.join(ROOT, p)
        if os.path.isfile(abs_p):
            rel = os.path.relpath(abs_p, ROOT).replace('\\', '/')
            wanted[rel] = abs_p
        elif os.path.isdir(abs_p):
            for dirpath, _, files in os.walk(abs_p):
                for fn in files:
                    full = os.path.join(dirpath, fn)
                    rel = os.path.relpath(full, ROOT).replace('\\', '/')
                    wanted[rel] = full
        elif warn_missing:
            print(f'  [warn] missing referenced asset: {p}')
    for d in deps:
        add(d)
    for rc in RUNTIME_CRITICAL:
        add(rc)
    # Bundle the startup scene itself plus sidecars (foliage, terrain paint, custom HUD .ui)
    add(scene_rel)
    for rel_side in (scene_rel + '.foliage', scene_rel + '.paint', scene_rel + '.ui'):
        add(rel_side, warn_missing=False)
    add('assets/quests', warn_missing=False)
    add('assets/ui', warn_missing=False)
    add('assets/sequences', warn_missing=False)
    add('assets/dialogues', warn_missing=False)

    # Transitively trace assets/... references from scripts, cutscenes, dialogues, UI canvases, and .gltf files
    TEXT_EXTS = ('.lua', '.hela_ui', '.ui', '.hela_seq', '.hela_dlg', '.hela_quest', '.hela')
    changed = True
    while changed:
        changed = False
        for rel, abs_p in list(wanted.items()):
            if rel in scanned:
                continue
            scanned.add(rel)
            low = rel.lower()
            if low.endswith('.gltf'):
                for p in gltf_deps(abs_p):
                    if os.path.isfile(p):
                        r2 = os.path.relpath(p, ROOT).replace('\\', '/')
                        if r2 not in wanted:
                            wanted[r2] = p
                            changed = True
            elif low.endswith(TEXT_EXTS):
                for ref in scan_text_asset_refs(abs_p):
                    abs_ref = os.path.join(ROOT, ref)
                    if os.path.isfile(abs_ref):
                        r2 = os.path.relpath(abs_ref, ROOT).replace('\\', '/')
                        if r2 not in wanted:
                            wanted[r2] = abs_ref
                            changed = True

    if include_demo_assets:
        add('assets/audio/xenolab', warn_missing=False)
        add('assets/textures/xenolab', warn_missing=False)
        add('assets/scripts/xenolab', warn_missing=False)
    return wanted

def main():
    ap = argparse.ArgumentParser(description='Package a Hela Engine game')
    ap.add_argument('--name', default='HelaGame')
    ap.add_argument('--scene', default='assets/scenes/yaksha_hollow.hela')
    ap.add_argument('--out', default='dist_package')
    ap.add_argument('--mode', choices=['minimal', 'full'], default='minimal')
    ap.add_argument('--zip', action='store_true')
    ap.add_argument('--cook-ktx2', action='store_true', help='Run HelaTexCooker to compress all textures to KTX2 (BC7)')
    ap.add_argument('--main-menu', action='store_true', help='Show the standalone game title screen on launch')
    ap.add_argument('--fullscreen', action='store_true', help='Launch the packaged game in fullscreen mode')
    ap.add_argument('--play-intro', action='store_true', help='Play intro sequence on launch')
    ap.add_argument('--backend', choices=['vulkan', 'opengl'], default='vulkan', help='Default graphics API written to hela_settings.ini')
    ap.add_argument('--include-demo-assets', action='store_true', help='Also bundle built-in Xenolab demo assets')
    ap.add_argument('--list-deps', nargs='?', const=None, metavar='SCENE')
    ap.add_argument('--dry-run', action='store_true', help='Report sizes only; do not copy anything')
    ap.add_argument('--exe', default='build/HelaEngine.exe')
    args = ap.parse_args()

    scene_arg = args.list_deps if args.list_deps else args.scene
    scene_abs = os.path.join(ROOT, scene_arg)
    if not os.path.isfile(scene_abs):
        print(f'scene not found: {scene_abs}')
        return 1

    deps = parse_scene_deps(scene_arg)
    print(f'scene: {scene_arg}')
    print(f'  direct references found: {len(deps)}')
    if args.list_deps is not None:
        for d in deps: print('   ', d)
        return 0

    if args.mode == 'full':
        excluded = {'assets/config'}
        wanted_all = []
        for dirpath, dirs, files in os.walk(os.path.join(ROOT, 'assets')):
            rel_dir = os.path.relpath(dirpath, ROOT).replace('\\', '/')
            for ex in excluded:
                if rel_dir == ex or rel_dir.startswith(ex + '/'):
                    dirs[:] = []
                    break
            else:
                for fn in files:
                    full = os.path.join(dirpath, fn)
                    wanted_all.append((os.path.relpath(full, ROOT).replace('\\', '/'), full))
        wanted = dict(wanted_all)
    else:
        wanted = collect_asset_files(deps, scene_arg, include_demo_assets=args.include_demo_assets)

    if args.cook_ktx2:
        tex_cooker_exe = os.path.join(ROOT, 'HelaTexCooker.exe')
        if not os.path.isfile(tex_cooker_exe):
            tex_cooker_exe = os.path.join(ROOT, 'build', 'HelaTexCooker.exe')
        if os.path.isfile(tex_cooker_exe):
            print('  running HelaTexCooker on textures...')
            subprocess.run([tex_cooker_exe, os.path.join(ROOT, 'assets', 'textures')])
        else:
            print('  HelaTexCooker.exe not found; skipping KTX2 cooking')

    total_bytes = sum(os.path.getsize(p) for p in wanted.values())
    print(f'  files to bundle: {len(wanted)}  ({total_bytes / 1e9:.2f} GB)')

    from collections import Counter
    size_by_top = Counter()
    for rel, p in wanted.items():
        parts = rel.split('/')
        top = '/'.join(parts[:2]) if len(parts) > 1 else parts[0]
        size_by_top[top] += os.path.getsize(p)
    for top, size in size_by_top.most_common(12):
        print(f'    {top:<45} {size / 1e6:>9.1f} MB')

    if args.dry_run:
        print('  [dry-run] no files were copied')
        return 0

    # emit the package
    pkg_dir = os.path.join(args.out, args.name)
    if os.path.isdir(pkg_dir):
        shutil.rmtree(pkg_dir)
    os.makedirs(pkg_dir, exist_ok=True)

    exe_src = os.path.join(ROOT, args.exe)
    if not os.path.isfile(exe_src):
        print(f'engine binary not found: {exe_src}')
        return 1
    shutil.copy2(exe_src, os.path.join(pkg_dir, args.name.replace(' ', '') + '.exe'))

    copied = 0
    for rel, abs_p in sorted(wanted.items()):
        dst = os.path.join(pkg_dir, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(abs_p, dst)
        copied += 1

    backend_label = 'Vulkan' if args.backend == 'vulkan' else 'OpenGL'
    # minimal manifest so the exe starts directly into the game in standalone mode
    with open(os.path.join(pkg_dir, 'game.manifest'), 'w', encoding='utf-8') as mf:
        mf.write(f'GameTitle={args.name}\n')
        mf.write(f'StartupScene={scene_arg}\n')
        mf.write(f'PlayIntro={"true" if args.play_intro else "false"}\n')
        mf.write(f'Fullscreen={"true" if args.fullscreen else "false"}\n')
        mf.write(f'ShowMainMenu={"true" if args.main_menu else "false"}\n')
        mf.write(f'GraphicsAPI={backend_label}\n')

    with open(os.path.join(pkg_dir, 'hela_settings.ini'), 'w', encoding='utf-8') as sf:
        sf.write(f'GraphicsAPI={backend_label}\n')

    with open(os.path.join(pkg_dir, 'README-PLAY.txt'), 'w', encoding='utf-8') as rf:
        rf.write(f'{args.name}\n\nDouble-click {args.name.replace(" ", "")}.exe to play.\n\n'
                 f'Built with Hela Engine. Report crashes with the .dmp written by\n'
                 f'%LOCALAPPDATA%/HelaEngine/crashes/\n')

        exe_pure = args.name.replace(' ', '') + '.exe'
    bat_path = os.path.join(pkg_dir, f'Launch_{args.name.replace(" ", "_")}.bat')
    with open(bat_path, 'w', encoding='utf-8') as bf:
        bf.write('@echo off\n')
        bf.write('cd /d "%~dp0"\n')
        bf.write(f'echo Launching {args.name}...\n')
        bf.write(f'start "" "%~dp0{exe_pure}"\n')

    # Also emit game.cfg as fallback
    shutil.copy2(os.path.join(pkg_dir, 'game.manifest'), os.path.join(pkg_dir, 'game.cfg'))

    print(f'  bundled {copied} files -> {pkg_dir}')

    if args.zip:
        zip_path = os.path.join(args.out, args.name.replace(' ', '_') + '.zip')
        with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
            for dirpath, _, files in os.walk(pkg_dir):
                for fn in files:
                    full = os.path.join(dirpath, fn)
                    rel = os.path.relpath(full, args.out)
                    zf.write(full, rel)
        print(f'  compressed -> {zip_path} ({os.path.getsize(zip_path) / 1e6:.1f} MB)')
    return 0

if __name__ == '__main__':
    sys.exit(main())
