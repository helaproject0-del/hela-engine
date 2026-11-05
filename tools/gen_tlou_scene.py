"""Generates assets/scenes/tlou_quarantine_zone.hela - a cinematic, TLOU-style overgrown street demo."""
import json, math, os, random

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PH = os.path.join(ROOT, 'assets', 'models', 'polyhaven')
OUT = os.path.join(ROOT, 'assets', 'scenes', 'tlou_quarantine_zone.hela')
TEX = 'assets/textures/polyhaven'
random.seed(14)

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
    """(minx,miny,minz,maxx,maxy,maxz) of a PolyHaven gltf in model space, or None."""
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
           script=None, interactive=None, player=False, skeletal=None, health=100):
    L = ['ENTITY_START', f'  ENTITY_ID {len(ents) + 1}', f'  TAG {tag}', '  ACTIVE 1',
         f'  IS_PLAYER {1 if player else 0}', f'  HEALTH {health:.4f} {health:.4f}',
         f'  TRANSFORM_POS {f(*pos)}', f'  TRANSFORM_ROT {f(*rot)}', f'  TRANSFORM_SCALE {f(*scale)}']
    if mesh:
        L += ['  HAS_MESH 1', f"  MESH_SHAPE {mesh.get('shape', 1)}", '  MESH_MAT 0', '  MESH_EMISSIVE 0.0000',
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
def tex(name, scale=0.25):
    return dict(shape=1, tri=1, tris=scale, albedo=f'{TEX}/{name}/{name}_diff.jpg',
                normal=f'{TEX}/{name}/{name}_nor.jpg', rough=0.9)

def block(tag, cx, cy, cz, sx, sy, sz, texname, ts=0.3, walk=False, solid=True, rot=0.0, color=(1, 1, 1)):
    m = tex(texname, ts); m['color'] = color
    entity(tag, (cx, cy, cz), (0, rot, 0), (sx, sy, sz), mesh=m,
           collider=((0, 0, 0), (1, 1, 1), walk) if solid else None)

def wall(tag, x0, z0, x1, z1, openings, texname, h=4.4, th=0.4, ts=0.3):
    """Axis-aligned wall with door/window openings: openings=[(centre_along, width, 'door'|'window')]."""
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
            piece(s, e, 2.5, h, f'{tag} lintel{n}')
        else:
            piece(s, e, 0, 1.0, f'{tag} sill{n}')
            piece(s, e, 2.4, h, f'{tag} head{n}')
        cur = e
    piece(cur, a1, 0, h, f'{tag} seg_end')

def prop(mid, x, z, rot=0.0, scale=1.0, y=0.0, tag=None, collide=True, script=None, interactive=None, ysink=0.0):
    """Place a downloaded PolyHaven gltf, sitting on the ground, with an AABB collider fitted to its real bounds."""
    path = f'assets/models/polyhaven/{mid}/{mid}_1k.gltf'
    b = bounds(mid)
    if b is None:
        print('missing model', mid)
        return
    sx = sz = scale
    sy = scale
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
        if mid.startswith(('fir_tree', 'pine_tree', 'island_tree', 'tree_small', 'jacaranda')):
            ew = ed = min(max(w, d) * 0.12 + 0.3, 1.0)
            rcx = rcz = 0.0
        if hh > 0.15 and ew > 0.05 and ed > 0.05:
            # collider size/center are in actor-local units (multiplied by scale), so divide by scale
            col = ((rcx / scale, (b[1] + b[4]) / 2, rcz / scale), (ew / scale, hh / scale, ed / scale), hh < 1.2)
    entity(tag or mid, (x, py, z), (0, rot, 0), (sx, sy, sz),
           mesh=dict(shape=4, model=path, tri=0), collider=col, script=script, interactive=interactive)

# ---------------------------------------------------------------- scene
HALF = 54.0
# --- terrain / road surfaces
block('Overgrown Ground', 0, -0.25, 0, 112, 0.5, 112, 'forest_ground_04', 0.18, walk=True)
block('Cracked Asphalt Road', 0, 0.03, 0, 8, 0.07, 100, 'worn_asphalt', 0.22, walk=True)
block('Cross Street', 0, 0.035, -8, 80, 0.07, 7, 'worn_asphalt', 0.22, walk=True)
for sx in (-5.8, 5.8):
    block('Sidewalk', sx, 0.07, 0, 3.2, 0.14, 100, 'overgrown_concrete_pavers', 0.3, walk=True)
block('Mud and Leaves Patch', -9, 0.04, 30, 9, 0.06, 13, 'brown_mud_leaves_01', 0.25, walk=True)
block('Mud and Leaves Patch', 11, 0.04, -30, 10, 0.06, 9, 'brown_mud_leaves_01', 0.25, walk=True)
block('Broken Plaza', 0, 0.045, 38, 14, 0.08, 14, 'cracked_concrete', 0.3, walk=True)

# invisible world boundary
for name, cx, cz, sx, sz in (('Boundary N', 0, -HALF, 112, 2), ('Boundary S', 0, HALF, 112, 2),
                             ('Boundary W', -HALF, 0, 2, 112), ('Boundary E', HALF, 0, 2, 112)):
    entity(name, (cx, 5, cz), scale=(sx, 10, sz), collider=((0, 0, 0), (1, 1, 1), False))

# --- player
entity('ThirdPersonPlayer', (0, 0.3, 40), (0, 180, 0), player=True,
       collider=((0, 0.9, 0), (0.7, 1.8, 0.7), False))
entity('Game Director', (0, -5, 0), script='assets/scripts/tlou_director.lua')

# --- ruined buildings ------------------------------------------------------
def building(name, x0, z0, x1, z1, door_side, wall_tex, facade_open, floor_tex='concrete_moss'):
    cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
    w, d = abs(x1 - x0), abs(z1 - z0)
    block(f'{name} Floor', cx, 0.1, cz, w, 0.2, d, floor_tex, 0.3, walk=True)
    # roof: collapsed - two partial slabs, one tilted down
    block(f'{name} Roof Slab', cx - w * 0.22, 4.55, cz - d * 0.2, w * 0.5, 0.35, d * 0.55, 'cracked_concrete', 0.3, solid=False)
    block(f'{name} Fallen Slab', cx + w * 0.22, 2.7, cz + d * 0.18, w * 0.38, 0.3, d * 0.4, 'cracked_concrete', 0.3, solid=False, rot=0)
    south, north = max(z0, z1), min(z0, z1)
    west, east = min(x0, x1), max(x0, x1)
    road_side_is_east = door_side == 'east'
    # side facing road gets doors/windows
    east_ops = [(cz - d * 0.25, 1.8, 'door'), (cz + d * 0.1, 1.8, 'window'), (cz + d * 0.33, 1.6, 'window')] if road_side_is_east else \
               [(cz - d * 0.1, 1.5, 'window'), (cz + d * 0.3, 1.5, 'window')]
    west_ops = [(cz - d * 0.25, 1.8, 'door'), (cz + d * 0.1, 1.8, 'window'), (cz + d * 0.33, 1.6, 'window')] if not road_side_is_east else \
               [(cz - d * 0.1, 1.5, 'window'), (cz + d * 0.3, 1.5, 'window')]
    wall(f'{name} East Wall', east, south, east, north, east_ops, wall_tex, 4.4)
    wall(f'{name} West Wall', west, south, west, north, west_ops, wall_tex, 4.4)
    wall(f'{name} North Wall', west, north, east, north, [(cx - w * 0.2, 1.6, 'window')], wall_tex, 4.4)
    wall(f'{name} South Wall', west, south, east, south, [(cx + w * 0.2, 1.6, 'window')], wall_tex, 3.4)
    # interior divider wall with doorway
    wall(f'{name} Divider', west, cz, east, cz, [(cx - w * 0.25, 1.6, 'door')], 'concrete_wall_004', 3.8, 0.3)

building('Apartment A', -26, 4, -10, 20, 'east', 'red_brick_03', True)
building('Apartment B', -26, -34, -10, -14, 'east', 'mossy_brick', True)
building('Pharmacy', 10, 4, 26, 20, 'west', 'concrete_wall_004', True, 'cracked_concrete')
building('Garage', 10, -36, 26, -16, 'west', 'red_brick_03', True, 'cracked_concrete')

# --- interior dressing (west apartment = keycard building)
prop('Sofa_01', -22.5, 13.0, 90, 1.0, tag='Torn Sofa')
prop('WoodenTable_01', -15, 7.0, 0, 1.0, tag='Dusty Table')
prop('Shelf_01', -24.8, 8.0, 90, 1.0, tag='Empty Shelf')
prop('ArmChair_01', -18.5, 16.5, 200, 1.0, tag='Armchair')
prop('GothicBed_01', -22, 17.5, 180, 1.0, tag='Bed')
prop('wheelchair_01', -18, 11.0, 35, 1.0, tag='Abandoned Wheelchair')
prop('Television_01', -24.5, 11.5, 90, 1.0, y=0.2, tag='Dead TV', collide=False)
prop('cardboard_box_01', -13, 17, 20, 1.0, y=0.2, tag='Cardboard Box')
prop('metal_trash_can', -13.5, 5.5, 0, 1.0, y=0.2, tag='Tipped Bin')
prop('vintage_suitcase', -14.5, 7.1, 15, 0.9, y=0.88, tag='Suitcase', collide=False)
entity('Keycard', (-15.0, 0.92, 7.15), (0, 20, 0), (0.12, 0.02, 0.08),
       mesh=dict(shape=1, tri=0, color=(0.9, 0.75, 0.1)), script='assets/scripts/tlou_pickup.lua',
       collider=((0, 0, 0), (1, 12, 1), True), interactive='[E] Pick up Keycard')

# apartment B (barricaded)
prop('GothicCabinet_01', -24.5, -22, 90, 1.0, tag='Cabinet')
prop('Ottoman_01', -16, -28, 20, 1.0, tag='Ottoman')
prop('ClassicConsole_01', -14, -17, 0, 1.0, tag='Console')
prop('wooden_crate_01', -20, -31, 30, 1.0, tag='Crate Stack')

# pharmacy / garage dressing
prop('Shelf_01', 24.8, 10, 90, 1.0, tag='Pharmacy Shelf')
prop('CashRegister_01', 14, 8, 180, 1.0, y=0.9, tag='Register', collide=False)
prop('WoodenTable_03', 14, 7.2, 0, 1.0, tag='Counter Table')
prop('tool_cart', 20, -22, 90, 1.0, tag='Tool Cart')
prop('portable_generator', 22.5, -30, 200, 1.0, tag='Generator')
prop('Drill_01', 14, -32, 0, 1.0, y=0.0, tag='Drill', collide=False)

# --- supplies (scavenge objective; names matter for tlou_director.lua)
def supply(name, mid, x, z, y, rot=0.0, scale=1.0):
    prop(mid, x, z, rot, scale, y=y, tag=name, collide=True, script='assets/scripts/tlou_pickup.lua',
         interactive=f'[E] Pick up {name}')
supply('Ammo Box', 'ammo_box', -19.5, 6.2, 0.2, 25)
supply('Canned Food', 'can_rusted', 14.5, 7.2, 0.78, 0)
supply('Water Jug', 'plastic_bottle_gallon', 20.5, -20, 0.2, 0)
supply('Fuel Can', 'metal_jerrycan_green', 23.5, -32, 0.2, 40)

# --- street dressing ---------------------------------------------------------
cars = [(-2.0, 22, 8), (2.2, 6, -171), (-1.5, -26, 15), (3.0, -42.0, -95)]
for i, (x, z, r) in enumerate(cars):
    prop('covered_car', x, z, r, 1.0, y=0.05, tag=f'Abandoned Car {i + 1}')

# jersey barriers forming the military checkpoint funnel
for i, x in enumerate((-6.5, -3.0, 3.2, 6.6)):
    prop('concrete_road_barrier', x, -38.5, 90 if abs(x) > 5 else 0, 1.0, y=0.05, tag=f'Barrier {i + 1}')
prop('concrete_road_barrier_02', -8.0, 32, 75, 1.0, y=0.05, tag='Roadblock A')
prop('concrete_road_barrier_02', 8.5, 25, 100, 1.0, y=0.05, tag='Roadblock B')
prop('concrete_road_barrier', -6.0, 12, 80, 1.0, y=0.05, tag='Roadblock C')
prop('concrete_road_barrier', 6.5, -20, 110, 1.0, y=0.05, tag='Roadblock D')

# checkpoint gate (interactive)
block('Gate Post W', -4.8, 1.9, -41, 0.5, 3.8, 0.5, 'rusty_metal_02', 0.6)
block('Gate Post E', 4.8, 1.9, -41, 0.5, 3.8, 0.5, 'rusty_metal_02', 0.6)
block('Gate Beam', 0, 3.95, -41, 10.1, 0.35, 0.5, 'rusty_metal_02', 0.6, solid=False)
entity('Checkpoint Gate', (0, 1.55, -41), scale=(9.2, 3.1, 0.35),
       mesh=dict(shape=1, tri=1, tris=0.6, albedo=f'{TEX}/rusty_metal_02/rusty_metal_02_diff.jpg',
                 normal=f'{TEX}/rusty_metal_02/rusty_metal_02_nor.jpg'),
       collider=((0, 0, 0), (1, 1, 1), False), script='assets/scripts/tlou_gate.lua',
       interactive='[E] Use keycard reader')
prop('security_camera_01', 4.6, -40.5, 200, 1.0, y=3.2, tag='Security Camera', collide=False)
for i, x in enumerate((-9, -12, -15, 9, 12, 15)):
    prop('modular_chainlink_fence', x, -41, 0, 1.0, tag=f'Fence {i + 1}')

# extraction zone beyond the gate
entity('Extraction Zone', (0, 0.2, -50), light=((1.0, 0.75, 0.4), 2.2, 14.0, True))
prop('Barrel_01', -2.5, -49, 0, 1.0, tag='Fire Barrel')
entity('Fire Barrel Glow', (-2.5, 1.1, -49), light=((1.0, 0.45, 0.12), 3.0, 9.0, True))
prop('covered_car', 4.0, -49.5, 160, 1.0, y=0.05, tag='Extraction Truck')

# litter & clutter
for i in range(26):
    side = random.choice((-1, 1))
    x = random.uniform(-4.3, 4.3); z = random.uniform(-36, 42)
    mid = random.choice(['old_tyre', 'trashbag', 'can_rusted', 'plastic_crate_01', 'wooden_crate_02', 'bark_debris_01', 'cardboard_box_01'])
    prop(mid, x, z, random.uniform(0, 360), 1.0, y=0.06, tag=f'Debris {i + 1}', collide=mid in ('plastic_crate_01', 'wooden_crate_02'))
for i, (x, z) in enumerate(((-7.2, 18), (7.4, 14), (-7.0, -10), (7.2, -26), (-7.0, 36), (7.2, 30))):
    prop('street_lamp_01', x, z, 90 if x < 0 else -90, 1.0, y=0.12, tag=f'Dead Street Lamp {i + 1}')
prop('fire_hydrant', -6.8, 24, 0, 1.0, y=0.12, tag='Hydrant')
prop('modular_street_seating', 7.2, 36, -90, 1.0, y=0.12, tag='Bench')
prop('painted_wooden_bench', -7.2, 40, 90, 1.0, y=0.12, tag='Park Bench')
prop('wooden_picnic_table', -12, 34, 20, 1.0, tag='Picnic Table')
prop('wooden_ladder', -10.2, 14, 90, 1.0, tag='Ladder')
prop('hand_truck', 8.3, 22, 40, 1.0, tag='Hand Truck')
prop('portable_searchlight', 9, -34, 30, 1.0, tag='Searchlight')
prop('wooden_barrels_01', 12, -20, 0, 1.0, tag='Barrels')
prop('old_military_crate', 8.2, -35, 10, 1.0, tag='Military Crate')
prop('wooden_military_crate', 9.6, -35.4, 0, 1.0, tag='Military Crate 2')
prop('Barrel_02', -8.5, -32, 0, 1.0, tag='Rusty Barrel')

# nature reclaiming: trees / rocks / stumps
def ring(models, count, rmin, rmax, tagp, collide=True):
    k = 0
    while k < count:
        x = random.uniform(-HALF + 2, HALF - 2); z = random.uniform(-HALF + 2, HALF - 2)
        if abs(x) < 9 and abs(z) < 50: continue          # keep road clear
        if abs(z + 8) < 6: continue                       # cross street
        if (-27 < x < -9 and (3 < z < 21 or -35 < z < -13)): continue   # buildings
        if (9 < x < 27 and (3 < z < 21 or -37 < z < -15)): continue
        if math.hypot(x, z) < rmin: continue
        k += 1
        mid = random.choice(models)
        prop(mid, x, z, random.uniform(0, 360), random.uniform(0.85, 1.35), tag=f'{tagp} {k}', collide=collide)

ring(['pine_tree_01', 'fir_tree_01'], 20, 10, 90, 'Pine')
ring(['island_tree_01', 'tree_small_02'], 8, 12, 90, 'Tree')
ring(['dead_tree_trunk', 'dead_tree_trunk_02', 'tree_stump_01', 'tree_stump_02'], 10, 8, 90, 'Deadwood')
ring(['rock_moss_set_01', 'rock_moss_set_02', 'boulder_01', 'coast_rocks_05'], 12, 8, 90, 'Rock')
for i, (x, z) in enumerate(((-8, 26), (7.5, 8), (-7.5, -18), (7.6, -30))):
    prop('tree_small_02', x, z, random.uniform(0, 360), 0.9, y=0.12, tag=f'Street Tree {i + 1}')
    prop('bark_debris_01', x + 1, z + 1, random.uniform(0, 360), 1.0, y=0.12, tag=f'Roots {i + 1}', collide=False)

# --- infected
infected = [(-17, -20, 'Clicker 1'), (-1.5, -8, 'Runner 1'), (-18, 12, 'Clicker 2'), (3, -30, 'Bloater 1'),
            (18, 10, 'Runner 2')]
for x, z, name in infected:
    entity(name, (x, 0.14, z), (0, random.uniform(0, 360), 0), skeletal='assets/animations/mocap_ue5/walking.fbx',
           script='assets/scripts/tlou_infected.lua', health=70,
           collider=((0, 0.9, 0), (0.7, 1.8, 0.7), False))

# --- bandage kits (heal 45) - see tlou_pickup.lua
for i, (x, z, y) in enumerate(((-22.0, 6.0, 0.2), (21.5, 17.0, 0.2), (-14.0, -30.0, 0.2))):
    prop('bleach_bottle', x, z, random.uniform(0, 360), 1.0, y=y, tag=f'Bandage Kit {i + 1}', script='assets/scripts/tlou_pickup.lua',
         interactive='[E] Pick up Bandage Kit')
# --- lighting accents (moody, warm pockets in cold morning mist)
entity('Apartment Window Glow', (-18, 3.2, 12), light=((1.0, 0.82, 0.55), 1.6, 11.0, False))
entity('Apartment Lantern', (-15, 1.6, 7.2), light=((1.0, 0.7, 0.35), 1.4, 7.0, True))
entity('Garage Work Light', (18, 3.0, -26), light=((0.85, 0.9, 1.0), 1.5, 10.0, True))
entity('Pharmacy Emergency Light', (17, 3.0, 12), light=((1.0, 0.2, 0.15), 1.2, 8.0, True))
entity('Gate Floodlight', (0, 4.6, -39), light=((0.9, 0.95, 1.0), 2.0, 16.0, True))
entity('Spawn Fill Light', (0, 4.0, 40), light=((0.8, 0.85, 1.0), 0.8, 12.0, False))

header = ['# HELA Engine Scene File v2.0', '# TLOU-style Quarantine Zone demo - generated by tools/gen_tlou_scene.py',
          'SCENE_VERSION 2', 'WEAPONS_ENABLED 1', 'TIME_OF_DAY 7.2000', 'FOG_DENSITY 0.4200', 'SUN_INTENSITY 0.8500',
          f'NUM_ENTITIES {len(ents)}', '']
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'w', newline='\n').write('\n'.join(header) + '\n' + '\n'.join(ents) + '\n')
print('wrote', OUT, len(ents), 'entities')
