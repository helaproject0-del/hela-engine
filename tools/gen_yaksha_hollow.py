"""Generates assets/scenes/yaksha_hollow.hela - YAKSHA HOLLOW, a Lankan-mythology third-person action game.

Design: a cursed ancient temple valley seized by the Yaksha vanguard. The player (Manny, the last
guardian of the Sun Order) must (1) kindle the Three Sun Braziers, (2) cleanse the Yaksha Vanguard
(4 kills), (3) claim the Relic of Dawn from the ruined library, (4) escape through the Night Gate.

Scene layout (north is -Z):
    z +46  Mahadwara Entrance (spawn)
    z   0  Old Courtyard (broken pillar ring)
    x -26  Vessagiri Library (west ruin) - Relic + Husk 1
    x +26  Raja Armory     (east ruin)  - Husk 2 inside, Hunter 1 outside
    z -20  Temple Steps (3 tiers) - Brute 1 + Hunter 2
    z -46  Night Gate (extraction)
"""
import json, math, os, random

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PH = os.path.join(ROOT, 'assets', 'models', 'polyhaven')
OUT = os.path.join(ROOT, 'assets', 'scenes', 'yaksha_hollow.hela')
TEX = 'assets/textures/polyhaven'
random.seed(77)

# ---------------------------------------------------------------- gltf bounds
def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]

def node_matrix(n):
    if 'matrix' in n:
        m = n['matrix']
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    t = n.get('translation', [0, 0, 0]); s = n.get('scale', [1, 1, 1]); q = n.get('rotation', [0, 0, 0, 1])
    x, y, z, w = q
    r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    return [[r[0][0] * s[0], r[0][1] * s[1], r[0][2] * s[2], t[0]],
            [r[1][0] * s[0], r[1][1] * s[1], r[1][2] * s[2], t[1]],
            [r[2][0] * s[0], r[2][1] * s[1], r[2][2] * s[2], t[2]],
            [0, 0, 0, 1]]

_bcache = {}
def bounds(mid):
    if mid in _bcache:
        return _bcache[mid]
    p = os.path.join(PH, mid, f'{mid}_1k.gltf')
    if not os.path.exists(p):
        _bcache[mid] = None
        return None
    g = json.load(open(p))
    lo = [1e9] * 3; hi = [-1e9] * 3
    def visit(i, parent):
        n = g['nodes'][i]
        m = mat_mul(parent, node_matrix(n))
        if 'mesh' in n:
            for prim in g['meshes'][n['mesh']]['primitives']:
                a = g['accessors'][prim['attributes']['POSITION']]
                for cx in (0, 1):
                    for cy in (0, 1):
                        for cz in (0, 1):
                            v = [(a['max'] if cx else a['min'])[0], (a['max'] if cy else a['min'])[1], (a['max'] if cz else a['min'])[2], 1]
                            w = [sum(m[r][c] * v[c] for c in range(4)) for r in range(3)]
                            for k in range(3):
                                lo[k] = min(lo[k], w[k]); hi[k] = max(hi[k], w[k])
        for c in n.get('children', []):
            visit(c, m)
    ident = [[1 if i == j else 0 for j in range(4)] for i in range(4)]
    for s in g['scenes'][g.get('scene', 0)]['nodes']:
        visit(s, ident)
    _bcache[mid] = tuple(lo + hi) if lo[0] < 1e8 else None
    return _bcache[mid]

# ---------------------------------------------------------------- entity writer
ents = []
def f(*v):
    return ' '.join(f'{x:.4f}' for x in v)

def entity(tag, pos, rot=(0, 0, 0), scale=(1, 1, 1), *, mesh=None, collider=None, light=None,
           script=None, interactive=None, player=False, skeletal=None, health=100, emissive=0.0):
    L = ['ENTITY_START', f'  ENTITY_ID {len(ents) + 1}', f'  TAG {tag}', '  ACTIVE 1',
         f'  IS_PLAYER {1 if player else 0}', f'  HEALTH {health:.4f} {health:.4f}',
         f'  TRANSFORM_POS {f(*pos)}', f'  TRANSFORM_ROT {f(*rot)}', f'  TRANSFORM_SCALE {f(*scale)}']
    if mesh:
        L += ['  HAS_MESH 1', f"  MESH_SHAPE {mesh.get('shape', 1)}", '  MESH_MAT 0',
              f'  MESH_EMISSIVE {mesh.get("emissive", emissive):.4f}',
              f"  MESH_TRIPLANAR {mesh.get('tri', 0)}", f"  MESH_TRIPLANAR_SCALE {mesh.get('tris', 1.0):.4f}",
              f"  MESH_MODEL_PATH {mesh.get('model', 'none')}"]
        if mesh.get('albedo'):
            L += [f"  MESH_ALBEDO_TEX {mesh['albedo']}"]
            if mesh.get('normal'):
                L += [f"  MESH_NORMAL_TEX {mesh['normal']}"]
        L += ['  MESH_METALLIC 0.0000', f"  MESH_ROUGHNESS {mesh.get('rough', 0.85):.4f}", '  MESH_AO 1.0000',
              f"  MESH_BASE_COLOR {f(*mesh.get('color', (1, 1, 1)))}", '  MESH_UV_SCALE 1.0000 1.0000']
    else:
        L += ['  HAS_MESH 0']
    if skeletal:
        L += ['  HAS_SKELETAL_MESH 1', f'  SKEL_MODEL_PATH {skeletal}', '  SKEL_CLIP_IDX 0',
              '  SKEL_SPEED 0.9000', '  SKEL_LOOP 1', '  SKEL_PLAYING 1']
    else:
        L += ['  HAS_SKELETAL_MESH 0']
    if light:
        c, i, r, fl = light
        L += ['  HAS_LIGHT 1', f'  LIGHT_COLOR {f(*c)}', f'  LIGHT_INTENSITY {i:.4f}', f'  LIGHT_RADIUS {r:.4f}',
              f'  LIGHT_FLICKERS {1 if fl else 0}']
    else:
        L += ['  HAS_LIGHT 0']
    if interactive:
        L += ['  HAS_INTERACTIVE 1', '  INTERACTIVE_TYPE 1', '  INTERACTIVE_INDEX 0', '  INTERACTIVE_LIT 0',
              '  INTERACTIVE_HEALTH 100.0000 100.0000', f'  INTERACTIVE_PROMPT {interactive}']
    else:
        L += ['  HAS_INTERACTIVE 0']
    if collider:
        cen, size, walk = collider
        L += ['  HAS_COLLIDER 1', '  COLLIDER_ENABLED 1', '  COLLIDER_TYPE 0', f'  COLLIDER_CENTER {f(*cen)}',
              f'  COLLIDER_SIZE {f(*size)}', '  COLLIDER_RADIUS 0.5000', f'  COLLIDER_WALKABLE {1 if walk else 0}',
              '  COLLIDER_TRIGGER 0']
    else:
        L += ['  HAS_COLLIDER 0']
    L += ['  HAS_RIGIDBODY 0', '  HAS_TRIGGER 0']
    if script:
        L += ['  HAS_SCRIPT 1', '  SCRIPT_ENABLED 1', f'  SCRIPT_PATH {script}']
    else:
        L += ['  HAS_SCRIPT 0']
    L += ['  HAS_AUDIO_SOURCE 0', '  HAS_CAMERA 0', 'ENTITY_END', '']
    ents.append('\n'.join(L))

# ---------------------------------------------------------------- builders
def tex(name, scale=0.3):
    return dict(shape=1, tri=1, tris=scale, albedo=f'{TEX}/{name}/{name}_diff.jpg',
                normal=f'{TEX}/{name}/{name}_nor.jpg', rough=0.9)

def block(tag, cx, cy, cz, sx, sy, sz, texname, ts=0.3, walk=False, solid=True, rot=0.0, color=(1, 1, 1)):
    m = tex(texname, ts); m['color'] = color
    entity(tag, (cx, cy, cz), (0, rot, 0), (sx, sy, sz), mesh=m,
           collider=((0, 0, 0), (1, 1, 1), walk) if solid else None)

def wall(tag, x0, z0, x1, z1, openings, texname, h=4.0, th=0.4, ts=0.3):
    """Axis-aligned wall with door/window openings."""
    horiz = abs(z1 - z0) < 1e-6
    a0, a1 = (min(x0, x1), max(x0, x1)) if horiz else (min(z0, z1), max(z0, z1))
    fixed = z0 if horiz else x0
    def piece(s, e, y0, y1, name):
        if e - s < 0.05 or y1 - y0 < 0.05:
            return
        c = (s + e) / 2; cy = (y0 + y1) / 2
        if horiz:
            block(name, c, cy, fixed, e - s, y1 - y0, th, texname, ts)
        else:
            block(name, fixed, cy, c, th, y1 - y0, e - s, texname, ts)
    cur = a0; n = 0
    for c, w, kind in sorted(openings):
        s, e = c - w / 2, c + w / 2
        n += 1
        piece(cur, s, 0, h, f'{tag} seg{n}')
        if kind == 'door':
            piece(s, e, 2.6, h, f'{tag} lintel{n}')
        else:
            piece(s, e, 0, 1.1, f'{tag} sill{n}')
            piece(s, e, 2.3, h, f'{tag} head{n}')
        cur = e
    piece(cur, a1, 0, h, f'{tag} seg_end')

def prop(mid, x, z, rot=0.0, scale=1.0, y=0.0, tag=None, collide=True, script=None, interactive=None, ysink=0.0):
    path = f'assets/models/polyhaven/{mid}/{mid}_1k.gltf'
    b = bounds(mid)
    if b is None:
        print('missing model', mid)
        return
    sx = sz = sy = scale
    py = y - b[1] * scale - ysink
    col = None
    if collide:
        w, d, hh = (b[3] - b[0]) * scale, (b[5] - b[2]) * scale, (b[4] - b[1]) * scale
        cx, cz = (b[0] + b[3]) / 2 * scale, (b[2] + b[5]) / 2 * scale
        r = math.radians(rot)
        c, s = abs(math.cos(r)), abs(math.sin(r))
        ew, ed = w * c + d * s, w * s + d * c
        rcx = cx * math.cos(r) + cz * math.sin(r)
        rcz = -cx * math.sin(r) + cz * math.cos(r)
        if mid.startswith(('fir_tree', 'pine_tree', 'island_tree', 'tree_small', 'fir_sapling')):
            ew = ed = min(max(w, d) * 0.12 + 0.3, 1.0)
            rcx = rcz = 0.0
        if hh > 0.15 and ew > 0.05 and ed > 0.05:
            col = ((rcx / scale, (b[1] + b[4]) / 2, rcz / scale), (ew / scale, hh / scale, ed / scale), hh < 1.2)
    entity(tag or mid, (x, py, z), (0, rot, 0), (sx, sy, sz),
           mesh=dict(shape=4, model=path, tri=0), collider=col, script=script, interactive=interactive)

HALF = 54.0
# ----------------------------------------------------------------- terrain base & realistic organic ground
block('Forest Floor Base', 0, -0.35, 0, 114, 0.7, 114, 'forest_ground_04', 0.16, walk=True)

# Sacred Ancient Processional Path (Overgrown mossy stone pavers)
block('Processional Path', 0, 0.04, -2, 5.4, 0.08, 92, 'overgrown_concrete_pavers', 0.24, walk=True)
# Weathered stone curbs framing the sacred path on East and West
block('Processional Curb W', -2.8, 0.08, -2, 0.35, 0.16, 92, 'mossy_brick', 0.38, walk=True)
block('Processional Curb E',  2.8, 0.08, -2, 0.35, 0.16, 92, 'mossy_brick', 0.38, walk=True)

# Entrance Arrival Pad & Courtyard Plaza (Overgrown ancient paving)
block('Path South Pad', 0, 0.04, 40, 12, 0.08, 10, 'brown_mud_leaves_01', 0.28, walk=True)
block('Courtyard Floor', 0, 0.05, -6, 26, 0.10, 20, 'overgrown_concrete_pavers', 0.24, walk=True)
block('Courtyard Curb N', 0, 0.10, -16.2, 26.4, 0.20, 0.45, 'concrete_moss', 0.4, walk=True)
block('Courtyard Curb S', 0, 0.10, 4.2, 26.4, 0.20, 0.45, 'concrete_moss', 0.4, walk=True)

# Winding Muddy Trails to the Ruins
block('West Path to Library', -19, 0.04, 12, 11, 0.08, 4.2, 'brown_mud_leaves_01', 0.28, walk=True)
block('East Path to Armory', 19, 0.04, 0, 11, 0.08, 4.2, 'brown_mud_leaves_01', 0.28, walk=True)

# Natural Earthen Terraces & Valley Mounds (Creating realistic ground elevations!)
block('West Valley Terrace A', -34, 0.35, 14, 22, 0.7, 32, 'forest_ground_04', 0.18, walk=True)
block('West Valley Terrace B', -38, 0.75, -12, 18, 1.1, 26, 'forest_ground_04', 0.18, walk=True)
block('East Valley Terrace A', 34, 0.35, -4, 22, 0.7, 32, 'forest_ground_04', 0.18, walk=True)
block('East Valley Terrace B', 38, 0.75, 20, 18, 1.1, 26, 'forest_ground_04', 0.18, walk=True)
block('North Temple Flank Mound W', -24, 0.55, -28, 16, 0.9, 22, 'forest_ground_04', 0.18, walk=True)
block('North Temple Flank Mound E',  24, 0.55, -28, 16, 0.9, 22, 'forest_ground_04', 0.18, walk=True)

# invisible world boundary
for name, cx, cz, sx, sz in (('Boundary N', 0, -HALF, 112, 2), ('Boundary S', 0, HALF, 112, 2),
                             ('Boundary W', -HALF, 0, 2, 112), ('Boundary E', HALF, 0, 2, 112)):
    entity(name, (cx, 5, cz), scale=(sx, 10, sz), collider=((0, 0, 0), (1, 1, 1), False))

# natural rock cliffs ring (visual boundary)
cliffs = [(-50, 26, 1.9), (-52, -6, 2.3), (-50, -28, 1.8), (-34, -48, 2.1), (0, -52, 2.4),
          (34, -48, 2.0), (50, -26, 2.2), (52, 2, 1.9), (50, 24, 2.1), (26, 50, 1.8),
          (-6, 52, 2.2), (-30, 48, 1.9)]
for i, (x, z, s) in enumerate(cliffs):
    prop('rock_face_01', x, z, random.uniform(0, 360), s, y=-0.4, tag=f'Cliff Face {i + 1}', collide=False)

# ----------------------------------------------------------------- player + director
entity('ThirdPersonPlayer', (0, 0.3, 42), (0, 180, 0), player=True,
       collider=((0, 0.9, 0), (0.7, 1.8, 0.7), False))
entity('Game Director', (0, -5, 0), script='assets/scripts/yaksha_director.lua')

# ============================================================= SOUTH: Mahadwara Entrance
block('Mahadwara Post W', -3.6, 2.1, 38, 1.15, 4.2, 1.15, 'mossy_brick', 0.55)
block('Mahadwara Post E', 3.6, 2.1, 38, 1.15, 4.2, 1.15, 'mossy_brick', 0.55)
block('Mahadwara Lintel W', -2.6, 4.15, 38, 2.6, 0.5, 1.15, 'cracked_concrete', 0.5, solid=False)
block('Mahadwara Arch Slab', 1.1, 4.6, 38, 2.2, 0.4, 1.1, 'cracked_concrete', 0.5, solid=False, rot=8)
block('Entrance Ruin Wall W', -7.6, 1.6, 38, 7.2, 3.2, 0.55, 'red_brick_03', 0.35)
block('Entrance Ruin Wall E', 7.6, 1.6, 38, 7.2, 3.2, 0.55, 'red_brick_03', 0.35)
prop('hand_truck', 5.8, 35.2, 40, 1.0, tag='Old Oxcart')
prop('wooden_crate_01', -6.2, 34.5, 15, 1.0, tag='Entrance Crate')
prop('Lantern_01', -4.9, 38.6, 0, 1.0, y=0.0, tag='Entrance Lantern W', collide=False)
prop('Lantern_01', 4.9, 38.6, 0, 1.0, y=0.0, tag='Entrance Lantern E', collide=False)
entity('Entrance Torch W', (-4.9, 1.5, 38.6), light=((1.0, 0.62, 0.25), 2.0, 10.0, True))
entity('Entrance Torch E', (4.9, 1.5, 38.6), light=((1.0, 0.62, 0.25), 2.0, 10.0, True))
prop('Barrel_02', 7.9, 33.0, 0, 1.0, tag='Entrance Barrel')

# Sun Brazier Anura (south kindle point) - cylinder brass with ember glow
entity('Sun Brazier Anura', (5.4, 0.9, 33.6), rot=(0, 0, 0), scale=(1.1, 1.1, 1.1),
       mesh=dict(shape=2, tri=0, emissive=1.3, color=(0.92, 0.66, 0.22), rough=0.3),
       collider=((0, 0, 0), (1.4, 1.8, 1.4), True),
       script='assets/scripts/yaksha_brazier.lua', interactive='[E] Kindle the Sun Brazier')
entity('Sun Brazier Anura Ember', (5.4, 2.25, 33.6), light=((1.0, 0.5, 0.12), 2.6, 11.0, True))
prop('wooden_barrels_01', -8.2, 36.5, 0, 1.0, tag='Entrance Barrel Stack')

# Ancient Guardian Stone Statues at the Sacred Entrance
prop('concrete_cat_statue', -2.9, 36.5, rot=25, scale=1.35, y=0.04, tag='Guardian Lion W', collide=True)
prop('concrete_cat_statue',  2.9, 36.5, rot=-25, scale=1.35, y=0.04, tag='Guardian Lion E', collide=True)

# Sacred Path Torches lining the Processional Road
for pz, px in ((26, -3.4), (12, 3.4), (-16, -3.4), (-32, 3.4)):
    prop('Lantern_01', px, pz, rot=0, scale=1.0, y=0.04, tag=f'Way Lantern {pz}', collide=False)
    entity(f'Way Torch {pz}', (px, 1.6, pz), light=((1.0, 0.65, 0.28), 1.8, 10.0, True))

# ============================================================= CENTRAL: Old Courtyard
# broken pillar ring (12 pillars, uneven heights)
ring_radius = 9.2
for i in range(12):
    a = math.radians(i * 30 + 15)
    px, pz = math.cos(a) * ring_radius, -6 + math.sin(a) * ring_radius
    h = 1.6 + (i * 37 % 5) * 0.5            # 1.6..3.6 m tall, varying breakage
    block(f'Moss Pillar {i + 1}', px, h / 2, pz, 0.95, h, 0.95, 'concrete_moss', 0.55)
    block(f'Pillar Base {i + 1}', px, 0.18, pz, 1.7, 0.36, 1.7, 'cracked_concrete', 0.6)
    if i in (2, 7, 9):                       # fallen capital blocks
        fx, fz = px + math.cos(a + 0.4) * 1.6, pz + math.sin(a + 0.4) * 1.6
        block(f'Fallen Capital {i + 1}', fx, 0.32, fz, 1.5, 0.65, 1.5, 'cracked_concrete', 0.55, solid=False, rot=random.uniform(0, 35))
# Sun Pedestal (decorative centrepiece) with the Dawn Dish
block('Sun Pedestal Base', 0, 0.35, -6, 2.6, 0.7, 2.6, 'concrete_moss', 0.5)
block('Sun Pedestal Column', 0, 1.35, -6, 1.25, 1.3, 1.25, 'concrete_moss', 0.5)
prop('brass_goblets', 0, -6, 0, 1.3, y=2.1, tag='Dawn Dish', collide=False)
entity('Pedestal Glow', (0, 2.6, -6), light=((1.0, 0.78, 0.3), 1.5, 8.0, False))
# scatter mossy rubble
for i in range(10):
    a = random.uniform(0, 6.283); r = random.uniform(3.5, 8.2)
    prop(random.choice(['rock_moss_set_01', 'rock_moss_set_02']), math.cos(a) * r, -6 + math.sin(a) * r,
         random.uniform(0, 360), random.uniform(0.6, 1.1), tag=f'Courtyard Rubble {i + 1}', collide=False)
entity('Courtyard Lantern W', (-11.5, 3.4, -6), light=((0.95, 0.8, 0.55), 1.4, 13.0, True))
entity('Courtyard Lantern E', (11.5, 3.4, -6), light=((0.95, 0.8, 0.55), 1.4, 13.0, True))

# ============================================================= WEST: Vessagiri Library (ruined)
def library():
    x0, z0, x1, z1 = -27.0, 7.0, -13.0, 21.0
    cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
    w, d = abs(x1 - x0), abs(z1 - z0)
    block('Library Floor', cx, 0.12, cz, w, 0.24, d, 'concrete_moss', 0.28, walk=True)
    block('Library Roof Slab', cx - 2.2, 4.35, cz - 1.5, w * 0.45, 0.3, d * 0.5, 'cracked_concrete', 0.3, solid=False)
    block('Library Fallen Slab', cx + 2.4, 2.45, cz + 1.8, w * 0.35, 0.28, d * 0.38, 'cracked_concrete', 0.3, solid=False)
    wall('Library East Wall', x1, z1, x1, z0, [(cz - 2.2, 1.9, 'door'), (cz + 2.4, 1.6, 'window')], 'red_brick_03', 4.0)
    wall('Library West Wall', x0, z1, x0, z0, [(cz, 1.8, 'window')], 'red_brick_03', 4.0)
    wall('Library North Wall', x0, z1, x1, z1, [(cx, 1.7, 'window')], 'mossy_brick', 3.6)
    wall('Library South Wall', x0, z0, x1, z0, [(cx - 1.6, 1.5, 'window')], 'red_brick_03', 3.2)
library()
prop('Shelf_01', -25.6, 10.2, 90, 1.0, tag='Dusty Shelf A')
prop('Shelf_01', -25.6, 17.5, 90, 1.0, tag='Dusty Shelf B')
prop('Shelf_01', -16.5, 11.0, 0, 1.0, tag='Broken Shelf')
prop('WoodenTable_01', -19.0, 14.2, 8, 1.0, tag='Library Table')
prop('book_encyclopedia_set_01', -19.2, 14.2, 30, 1.0, y=0.95, tag='Fallen Books', collide=False)
prop('ArmChair_01', -15.5, 18.2, 210, 1.0, tag='Dusty Armchair')
prop('Sofa_01', -22.0, 18.6, 160, 1.0, tag='Moldy Sofa')
prop('antique_ceramic_vase_01', -14.2, 8.2, 0, 1.0, y=0.0, tag='Offering Vase', collide=False)
# The Relic of Dawn - a golden blade resting on the library table
entity('Relic of Dawn', (-19.0, 1.28, 14.2), rot=(0, 25, 90), scale=(1.0, 1.0, 1.0),
       mesh=dict(shape=4, model='assets/models/polyhaven/antique_katana_01/antique_katana_01_1k.gltf', tri=0,
                 emissive=0.85, color=(1.0, 0.82, 0.35)),
       script='assets/scripts/yaksha_pickup.lua', interactive='[E] Claim the Relic of Dawn',
       collider=((0, 0, 0), (2.2, 1.2, 2.2), True))
entity('Relic Glare', (-19.0, 2.4, 14.2), light=((1.0, 0.8, 0.3), 2.2, 9.0, True))
# Husk 1 - library guardian
entity('Husk 1', (-17.5, 0.14, 13.0), (0, 205, 0),
       skeletal='assets/animations/mocap_ue5/walking.fbx', health=70,
       collider=((0, 0.9, 0), (0.7, 1.8, 0.7), False), script='assets/scripts/yaksha_ai.lua')
# Herbal Pot 1 (heal) - properly placed prop
prop('can_rusted', -22.6, 13.0, 0, 1.0, y=0.2, tag='Herbal Pot 1', script='assets/scripts/yaksha_pickup.lua',
     interactive='[E] Herbal Pot (heal 40)')
# Sun Brazier Beta (library door)
entity('Sun Brazier Beta', (-19.0, 0.9, 4.6), rot=(0, 0, 0), scale=(1.1, 1.1, 1.1),
       mesh=dict(shape=2, tri=0, emissive=1.3, color=(0.92, 0.66, 0.22), rough=0.3),
       collider=((0, 0, 0), (1.4, 1.8, 1.4), True),
       script='assets/scripts/yaksha_brazier.lua', interactive='[E] Kindle the Sun Brazier')
entity('Sun Brazier Beta Ember', (-19.0, 2.25, 4.6), light=((1.0, 0.5, 0.12), 2.6, 11.0, True))

# ============================================================= EAST: Raja Armory (ruined)
def armory():
    x0, z0, x1, z1 = 13.0, -11.0, 27.0, 5.0
    cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
    w, d = abs(x1 - x0), abs(z1 - z0)
    block('Armory Floor', cx, 0.12, cz, w, 0.24, d, 'cracked_concrete', 0.28, walk=True)
    block('Armory Roof Slab', cx + 1.8, 4.3, cz + 1.2, w * 0.4, 0.3, d * 0.45, 'concrete_wall_004', 0.3, solid=False)
    wall('Armory West Wall', x0, z1, x0, z0, [(cz - 1.2, 1.9, 'door'), (cz + 2.6, 1.6, 'window')], 'concrete_wall_004', 4.0)
    wall('Armory East Wall', x1, z1, x1, z0, [(cz, 1.8, 'window')], 'concrete_wall_004', 4.0)
    wall('Armory North Wall', x0, z1, x1, z1, [(cx + 1.5, 1.6, 'window')], 'concrete_wall_004', 4.0)
    wall('Armory South Wall', x0, z0, x1, z0, [(cx, 1.7, 'door')], 'concrete_wall_004', 3.4)
armory()
prop('old_military_crate', 15.2, -8.2, 15, 1.0, tag='Military Crate A')
prop('wooden_military_crate', 23.5, -8.6, 40, 1.0, tag='Military Crate B')
prop('ammo_box', 16.4, 1.6, 20, 1.0, tag='Armory Ammo Box')
prop('can_rusted', 19.0, -6.6, 0, 0.8, y=0.2, tag='Armory Tins', collide=False)
prop('bolt_action_rifle_7_62', 24.6, -1.5, 75, 1.0, y=0.75, tag='Old Rifle Rack', collide=False)
prop('service_pistol', 24.6, -0.6, 75, 1.0, y=0.75, tag='Old Pistol Rack', collide=False)
prop('tool_cart', 25.3, -9.6, 90, 1.0, tag='Armory Tool Cart')
prop('metal_jerrycan_green', 14.2, -9.4, 0, 1.0, tag='Fuel Canister')
prop('wooden_crate_02', 23.0, 3.0, 30, 1.0, tag='Armory Crate Stack')
prop('Barrel_01', 25.6, 3.6, 0, 1.0, tag='Armory Barrel')
entity('Herbal Pot 2', (16.8, 0.55, -2.0), (0, 0, 0), (0.42, 0.42, 0.42),
       mesh=dict(shape=2, tri=0, color=(0.35, 0.62, 0.38), rough=0.4),
       script='assets/scripts/yaksha_pickup.lua', interactive='[E] Herbal Pot (heal 40)')
entity('Husk 2', (19.6, 0.14, -3.2), (0, 130, 0),
       skeletal='assets/animations/mocap_ue5/walking.fbx', health=70,
       collider=((0, 0.9, 0), (0.7, 1.8, 0.7), False), script='assets/scripts/yaksha_ai.lua')
entity('Hunter 1', (22.0, 0.14, 12.5), (0, 0, 0),
       skeletal='assets/animations/mocap_ue5/walking.fbx', health=85,
       collider=((0, 0.9, 0), (0.7, 1.8, 0.7), False), script='assets/scripts/yaksha_ai.lua')
# Sun Brazier Gamma (armory door)
entity('Sun Brazier Gamma', (14.0, 0.9, 6.3), rot=(0, 0, 0), scale=(1.1, 1.1, 1.1),
       mesh=dict(shape=2, tri=0, emissive=1.3, color=(0.92, 0.66, 0.22), rough=0.3),
       collider=((0, 0, 0), (1.4, 1.8, 1.4), True),
       script='assets/scripts/yaksha_brazier.lua', interactive='[E] Kindle the Sun Brazier')
entity('Sun Brazier Gamma Ember', (14.0, 2.25, 6.3), light=((1.0, 0.5, 0.12), 2.6, 11.0, True))

# ============================================================= NORTH: Temple Steps & Night Gate
# 3-tier terrace steps ascending northward
block('Temple Tier 1', 0, 0.20, -20.3, 17.0, 0.4, 2.4, 'cracked_concrete', 0.32, walk=True)
block('Temple Tier 2', 0, 0.40, -23.7, 15.0, 0.8, 2.2, 'concrete_moss', 0.32, walk=True)
block('Temple Tier 3', 0, 0.60, -26.9, 13.0, 1.2, 2.0, 'concrete_moss', 0.32, walk=True)
block('Temple Landing', 0, 0.80, -31.0, 13.0, 1.6, 5.2, 'cracked_concrete', 0.32, walk=True)
tier_tops = [0.4, 0.8, 1.2]
tier_zs = [-20.3, -23.7, -26.9]
for i, (tx, tz) in enumerate(((-6.6, -20.3), (6.6, -20.3), (-5.6, -23.7), (5.6, -23.7), (-4.8, -26.9), (4.8, -26.9))):
    tier_i = i // 2
    ty = tier_tops[tier_i]
    block(f'Temple Pillar {i + 1}', tx, ty + 1.5, tier_zs[tier_i], 0.9, 3.0, 0.9, 'concrete_moss', 0.5)
# temple torches on the landing (landing top y = 1.6)
prop('Barrel_01', -4.6, -31.0, 0, 1.0, y=1.6, tag='Temple Barrel W')
prop('Barrel_01', 4.6, -31.0, 0, 1.0, y=1.6, tag='Temple Barrel E')
entity('Temple Torch W', (-4.6, 2.8, -31.0), light=((1.0, 0.55, 0.15), 2.6, 10.0, True))
entity('Temple Torch E', (4.6, 2.8, -31.0), light=((1.0, 0.55, 0.15), 2.6, 10.0, True))
# Night Gate (extraction) - opens only once the Relic is claimed
block('Night Gate Post W', -4.7, 2.5, -44, 0.62, 5.0, 0.62, 'concrete_moss', 0.6)
block('Night Gate Post E', 4.7, 2.5, -44, 0.62, 5.0, 0.62, 'concrete_moss', 0.6)
block('Night Gate Beam', 0, 5.25, -44, 10.4, 0.45, 0.62, 'concrete_moss', 0.6, solid=False)
entity('Night Gate', (0, 2.15, -44), scale=(9.0, 4.3, 0.4),
       mesh=dict(shape=1, tri=1, tris=0.55, albedo=f'{TEX}/rusty_metal_02/rusty_metal_02_diff.jpg',
                 normal=f'{TEX}/rusty_metal_02/rusty_metal_02_nor.jpg', color=(0.55, 0.52, 0.6)),
       collider=((0, 0, 0), (1, 1, 1), False), script='assets/scripts/yaksha_gate.lua',
       interactive='[E] Offer the Relic of Dawn')
prop('Lantern_01', -6.3, -43.6, 0, 1.1, tag='Night Gate Lantern W', collide=False)
prop('Lantern_01', 6.3, -43.6, 0, 1.1, tag='Night Gate Lantern E', collide=False)
entity('Night Gate Glow W', (-6.3, 1.5, -43.6), light=((0.7, 0.75, 1.0), 2.0, 10.0, False))
entity('Night Gate Glow E', (6.3, 1.5, -43.6), light=((0.7, 0.75, 1.0), 2.0, 10.0, False))
entity('Escape Gleam', (0, 2.0, -50), light=((0.75, 0.8, 1.0), 2.6, 15.0, True))
# vanguards guarding the way north
for name, x, z, y, yaw, hp in (('Hunter 2', 2.5, -31.5, 1.7, 180, 85), ('Brute 1', 0.0, -38.5, 0.14, 180, 300)):
    entity(name, (x, y, z), (0, yaw, 0), skeletal='assets/animations/mocap_ue5/walking.fbx',
           health=hp, collider=((0, 0.9, 0), (0.7, 1.8, 0.7), False),
           script='assets/scripts/yaksha_ai.lua')
# Herbal Pot 3 on the temple landing
entity('Herbal Pot 3', (-3.4, 1.8, -31.0), (0, 0, 0), (0.42, 0.42, 0.42),
       mesh=dict(shape=2, tri=0, color=(0.35, 0.62, 0.38), rough=0.4),
       script='assets/scripts/yaksha_pickup.lua', interactive='[E] Herbal Pot (heal 40)')

# ============================================================= forest scatter
KEEP_OUT = [
    (0, 42, 6.5, 6.5),         # spawn
    (0, -31, 9, 6),            # temple landing
    (-20, 14, 10, 9), (20, -3, 10, 10),   # library, armory
    (0, -6, 13, 12),           # courtyard
    (0, 12, 5, 46),            # processional path
    (0, -20, 9, 4), (0, -24, 8.5, 3.5), (0, -27.5, 7.5, 3),   # tiers
    (0, -44, 7, 4),            # gate
    (-19, 12, 6, 5), (19, 0, 6, 5),       # side paths
]
def clear_of_keep_out(x, z):
    for (cx, cz, rx, rz) in KEEP_OUT:
        if abs(x - cx) < rx and abs(z - cz) < rz:
            return False
    return True

placed = 0
tries = 0
while placed < 34 and tries < 400:
    tries += 1
    x, z = random.uniform(-HALF + 4, HALF - 4), random.uniform(-HALF + 4, HALF - 4)
    if not clear_of_keep_out(x, z):
        continue
    mid = random.choice(['island_tree_01', 'tree_small_02', 'fir_sapling'])
    prop(mid, x, z, random.uniform(0, 360), random.uniform(0.85, 1.3), tag=f'Grove Tree {placed + 1}')
    placed += 1
placed = 0
tries = 0
while placed < 16 and tries < 300:
    tries += 1
    x, z = random.uniform(-HALF + 4, HALF - 4), random.uniform(-HALF + 4, HALF - 4)
    if not clear_of_keep_out(x, z):
        continue
    mid = random.choice(['rock_moss_set_01', 'rock_moss_set_02', 'boulder_01', 'coast_rocks_05'])
    prop(mid, x, z, random.uniform(0, 360), random.uniform(0.8, 1.6), tag=f'Valley Rock {placed + 1}')
    placed += 1
placed = 0
tries = 0
while placed < 12 and tries < 300:
    tries += 1
    x, z = random.uniform(-HALF + 4, HALF - 4), random.uniform(-HALF + 4, HALF - 4)
    if not clear_of_keep_out(x, z):
        continue
    mid = random.choice(['dead_tree_trunk', 'dead_tree_trunk_02', 'tree_stump_01', 'tree_stump_02'])
    prop(mid, x, z, random.uniform(0, 360), random.uniform(0.85, 1.3), tag=f'Deadwood {placed + 1}')
    placed += 1
# a fallen log and mushrooms near the path
prop('dead_tree_trunk_02', -4.6, 22.0, 75, 1.15, tag='Fallen Trunk')
prop('bark_debris_01', 4.2, 16.0, 30, 1.0, y=0.1, tag='Path Debris 1', collide=False)
prop('bark_debris_01', -3.8, -14.5, 210, 1.0, y=0.1, tag='Path Debris 2', collide=False)

# Wild tropical flora & ancient ruin flowers
placed_fl = 0
tries_fl = 0
while placed_fl < 24 and tries_fl < 300:
    tries_fl += 1
    x, z = random.uniform(-HALF + 4, HALF - 4), random.uniform(-HALF + 4, HALF - 4)
    if not clear_of_keep_out(x, z):
        continue
    fmid = random.choice(['flower_gazania', 'anthurium_botany_01', 'calathea_orbifolia_01', 'didelta_spinosa'])
    prop(fmid, x, z, random.uniform(0, 360), random.uniform(0.7, 1.2), tag=f'Jungle Flora {placed_fl + 1}', collide=False)
    placed_fl += 1

# Warm Golden Hour Sunset Atmosphere
entity('Sunset Golden Fill North', (0, 8.0, -20), light=((1.0, 0.68, 0.32), 1.35, 48.0, False))
entity('Sunset Ambient South', (0, 8.0, 26), light=((0.95, 0.58, 0.26), 1.20, 48.0, False))

header = ['# HELA Engine Scene File v2.0',
          '# YAKSHA HOLLOW - a Lankan-mythology third-person action game, generated by tools/gen_yaksha_hollow.py',
          'SCENE_VERSION 2', 'WEAPONS_ENABLED 1', 'TIME_OF_DAY 17.8500', 'FOG_DENSITY 0.2800', 'SUN_INTENSITY 1.3500',
          f'NUM_ENTITIES {len(ents)}', '']
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'w', newline='\n').write('\n'.join(header) + '\n' + '\n'.join(ents) + '\n')
print('wrote', OUT, len(ents), 'entities')
