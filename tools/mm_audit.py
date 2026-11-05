"""MM database audit tool for Hela Engine (EMP1 .emp MotionPack + EMM1 .emm SkinnedModel).

Usage:
    python tools/mm_audit.py [--emp assets/motion/motorica.emp] [--emm assets/models/player/ue5_manny/manny.emm]

What it checks (read-only):
    - EMP/EMM magic + structural integrity
    - Per-clip: name, frames, duration, loop flag, average root speed, gait classification
      (mirrors MotionDatabase::build name-prefix rules in MotoricaSystem.h)
    - Junk filters: NaN/Inf quaternions, unnormalized rest poses, zero-frame clips, duplicate names
    - Aggregate gait stats and a quick "database build readiness" verdict.

This does NOT modify the assets; it only reads and reports. Use it in CI or before committing
any new .emp/.emm dataset produced by the (private) Ember Engine packer.
"""
import argparse, math, struct, sys, os
from collections import Counter

def u8(f):   return struct.unpack('<B', f.read(1))[0]
def i32(f):  return struct.unpack('<i', f.read(4))[0]
def u32(f):  return struct.unpack('<I', f.read(4))[0]
def f32(f):  return struct.unpack('<f', f.read(4))[0]
def f32s(f, n): return struct.unpack('<%df' % n, f.read(4 * n))

def quat_norm2(q): return q[0]**2 + q[1]**2 + q[2]**2 + q[3]**2

def classify_gait(name):
    lower = name.lower()
    if 'idle' in lower: return 'idle'
    for p, g in (('walking/', 'walk'), ('running/', 'run'), ('sprinting/', 'sprint')):
        if lower.startswith(p): return g
    if any(k in lower for k in ('strafe', 'circle', 'breakout', 'square', 'shuffle', 'startstop', 'turn')):
        return 'transition-like'
    if lower.startswith('transitions/'): return 'transition'
    return 'other'

def parse_emp(path):
    with open(path, 'rb') as f:
        magic = f.read(4)
        if magic != b'EMP1':
            raise SystemExit(f'EMP magic mismatch: {magic!r} (expected EMP1)')
        nj = u32(f)
        joints = []
        for _ in range(nj):
            nl = u8(f)
            name = f.read(nl).decode('ascii', 'replace')
            par = i32(f)
            t = f32s(f, 3)
            r = f32s(f, 4)
            joints.append((name, par, t, r))
        nc = u32(f)
        clips = []
        for _ in range(nc):
            nl = u8(f)
            name = f.read(nl).decode('ascii', 'replace')
            loop = u8(f)
            fps = f32(f)
            n = u32(f)
            per_frame = 4 * nj + 6
            frames = []
            root0 = None
            root1 = None
            nan_count = 0
            bad_quats = 0
            for fr in range(n):
                row = list(f32s(f, per_frame))
                frames.append(row)
                # sequential layout: j0 pos(3) rot(4) | j1 pos(3) rot(4) | j>=2 rot(4)
                rootP = row[0:3]
                quats = [row[3:7], row[10:14]]
                for j in range(2, nj):
                    off = 14 + 4 * (j - 2)
                    quats.append(row[off:off + 4])
                for quat in quats:
                    if any(math.isnan(x) for x in quat):
                        nan_count += 1
                    elif abs(quat_norm2(quat) - 1.0) > 0.25:
                        bad_quats += 1
                if fr == 0: root0 = rootP
                root1 = rootP
            clips.append({
                'name': name, 'loop': loop != 0, 'fps': fps, 'frames': n,
                'duration': (n - 1) / fps if n > 1 else 1.0 / fps,
                'root_delta': (math.dist(root0, root1) if root0 and root1 else 0.0),
                'gait': classify_gait(name),
                'nan_quats': nan_count, 'bad_quats': bad_quats,
                'joints': nj,
            })
        return joints, clips

def fmt_row(c):
    return f"{c['name']:<70} {c['frames']:>4}f {c['duration']:>6.2f}s {'loop' if c['loop'] else '    '} {c['gait']:<14} rootNet={c['root_delta']:>7.2f}m"

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--emp', default='assets/motion/motorica.emp')
    ap.add_argument('--emm', default='assets/models/player/ue5_manny/manny.emm')
    args = ap.parse_args()

    print('=' * 88)
    print('HELA Engine - Motorica MM database audit')
    print('=' * 88)

    if os.path.exists(args.emp):
        joints, clips = parse_emp(args.emp)
        print(f'\n[EMP] {args.emp}')
        print(f'  joints={len(joints)}   clips={len(clips)}')
        print('  joint list:')
        for name, par, t, r in joints:
            flag = '' if abs(quat_norm2(r) - 1.0) < 0.25 else '  <-- REST QUAT NOT UNIT'
            print(f'    {name:<24} parent={par:>3}{flag}')

        gait = Counter(c['gait'] for c in clips)
        total_frames = sum(c['frames'] for c in clips)
        print('\n  gait distribution:')
        for g, n in sorted(gait.items(), key=lambda kv: -kv[1]):
            print(f'    {g:<14} {n:>4} clips')
        print(f'  total frames: {total_frames:,}  ({total_frames / 30.0 / 60.0:.1f} minutes @30fps)')

        print('\n  clips (name | frames dur loop gait rootNet):')
        for c in sorted(clips, key=lambda c: (c['gait'], c['name'])):
            print('   ', fmt_row(c))

        issues = []
        for c in clips:
            if c['frames'] == 0: issues.append(f"zero-frame clip: {c['name']}")
            if c['nan_quats']: issues.append(f"NaN quaternions: {c['name']} ({c['nan_quats']})")
            if c['bad_quats']: issues.append(f"unnormalized quats: {c['name']} ({c['bad_quats']})")
        names = [c['name'] for c in clips]
        for dup, count in Counter(names).items():
            if count > 1: issues.append(f'duplicate clip name: {dup} x{count}')
        missing = [g for g in ('idle', 'walk', 'run', 'sprint') if gait.get(g, 0) == 0]
        if missing: issues.append(f'MISSING gait families: {missing}')

        if issues:
            print('\n  ISSUES FOUND:')
            for i in issues: print(f'    ! {i}')
        else:
            print('\n  no structural issues detected')
        print(f'\n  verdict: {"FAIL" if issues else "PASS"}')
    else:
        print(f'\n[EMP] NOT FOUND: {args.emp}')

    if args.emm and os.path.exists(args.emm):
        with open(args.emm, 'rb') as f:
            magic = f.read(4)
            if magic != b'EMM1':
                print(f'\n[EMM] magic mismatch: {magic!r}')
            else:
                nb = u32(f)
                bones = []
                for _ in range(nb):
                    nl = u8(f)
                    bones.append(f.read(nl).decode('ascii', 'replace'))
                    f.read(4 + 28)
                np_ = u32(f)
                nv = ni = 0
                for _ in range(np_):
                    mat = u32(f)
                    pv, pi = u32(f), u32(f)
                    nv += pv
                    ni += pi
                    f.seek(pv * 52 + pi * 4, 1)  # skip vertex+index buffers before the next part header
                ok = f.tell() == os.path.getsize(args.emm)
                print(f'\n[EMM] {args.emm}: bones={nb} parts={np_} verts={nv:,} indices={ni:,} consumed={"exact" if ok else "MISALIGNED"}')
    elif args.emm:
        print(f'\n[EMM] NOT FOUND: {args.emm}')

    print('=' * 88)
    return 0

if __name__ == '__main__':
    sys.exit(main())
