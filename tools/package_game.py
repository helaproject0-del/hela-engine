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
import argparse, json, os, re, shutil, sys, zipfile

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
    'assets/config/third_person.cfg',
]

def parse_scene_deps(scene_path):
    path = os.path.join(ROOT, scene_path) if not os.path.isabs(scene_path) else scene_path
    deps = []
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        for raw in f:
            line = raw.strip()
            m = re.match(r'^(MESH_MODEL_PATH|MESH_ALBEDO_TEX|MESH_NORMAL_TEX|SKEL_MODEL_PATH|SCRIPT_PATH)\s+(.+)$', line)
            if not m:
                continue
            key, val = m.group(1), m.group(2).strip()
            if val.lower() in ('none', '0'):
                continue
            deps.append(val.replace('\\', '/'))
    return deps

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

def collect_asset_files(deps, scene_rel):
    wanted = dict()   # relative-to-ROOT -> abs
    def add(p):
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
        else:
            print(f'  [warn] missing referenced asset: {p}')
    for d in deps:
        add(d)
    for rc in RUNTIME_CRITICAL:
        add(rc)
    # .gltf external references for any gltf we collected
    extra = []
    for rel, abs_p in list(wanted.items()):
        if rel.lower().endswith('.gltf'):
            extra.extend(gltf_deps(abs_p))
    for p in extra:
        if os.path.isfile(p):
            rel = os.path.relpath(p, ROOT).replace('\\', '/')
            wanted[rel] = p
    return wanted

def main():
    ap = argparse.ArgumentParser(description='Package a Hela Engine game')
    ap.add_argument('--name', default='HelaGame')
    ap.add_argument('--scene', default='assets/scenes/yaksha_hollow.hela')
    ap.add_argument('--out', default='dist_package')
    ap.add_argument('--mode', choices=['minimal', 'full'], default='minimal')
    ap.add_argument('--zip', action='store_true')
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
        wanted = collect_asset_files(deps, scene_arg)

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

    # minimal manifest so the exe starts directly into the game in standalone mode
    with open(os.path.join(pkg_dir, 'game.manifest'), 'w', encoding='utf-8') as mf:
        mf.write(f'GameTitle={args.name}\n')
        mf.write(f'StartupScene={scene_arg}\n')
        mf.write('PlayIntro=false\n')
        mf.write('Fullscreen=true\n')

    with open(os.path.join(pkg_dir, 'README-PLAY.txt'), 'w', encoding='utf-8') as rf:
        rf.write(f'{args.name}\n\nDouble-click {args.name.replace(" ", "")}.exe to play.\n\n'
                 f'Built with Hela Engine. Report crashes with the .dmp written by\n'
                 f'%LOCALAPPDATA%/HelaEngine/crashes/\n')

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
