#!/usr/bin/env python3
"""
Generate High-Detail Sculpted Sci-Fi Weapon Arsenal (8 Weapons + Frag Grenade)
& Photorealistic Facility Architecture / Hive / Escape Shuttle 3D Kit (.obj)
for USCSS ACHERON // SUB-LEVEL 04 (HELA Engine).

Weapon Orientation Convention (verified against TransformComponent::GetTransform):
  Local -Z = Barrel forward downrange
  Local +Y = Top rail / iron sights / scope
  Local +X = Right side of weapon
  Origin (0, 0, 0) = Primary grip / receiver pivot
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from generate_xenomorph_kit import MeshBuilder, OUT_DIR


def add_barrel(m: MeshBuilder, x, y, z0, z1, r, seg=16, ring_count=0):
    """Add a horizontal cylinder barrel along Z from z0 to z1."""
    pts = [(x, y, z0), (x, y, z1)]
    m.add_tube_along_curve(pts, [(r, r), (r, r)], seg=seg, rib_amp=0.06 if ring_count > 0 else 0.0, rib_cycles=ring_count)


def add_chamfered_bar(m: MeshBuilder, cx, cy, cz, sx, sy, sz, ch=0.008, rot_x=0.0):
    """Machined beveled/chamfered receiver prism along Z — catches sleek specular highlights instead of raw cubes!"""
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    c = min(ch, hx * 0.42, hy * 0.42)
    profile = [
        (-hx + c, -hy), ( hx - c, -hy), ( hx, -hy + c), ( hx,  hy - c),
        ( hx - c,  hy), (-hx + c,  hy), (-hx,  hy - c), (-hx, -hy + c),
    ]
    rx = math.radians(rot_x)
    cr, sr = math.cos(rx), math.sin(rx)

    def xf(px, py, pz):
        y2 = py * cr - pz * sr
        z2 = py * sr + pz * cr
        return (px + cx, y2 + cy, z2 + cz)

    cz_in = min(c * 0.8, hz * 0.25)
    z_levels = [
        ( hz,          0.88),
        ( hz - cz_in,  1.00),
        (-hz + cz_in,  1.00),
        (-hz,          0.88),
    ]
    rings = []
    for zl, sc in z_levels:
        rings.append([xf(px * sc, py * sc, zl) for px, py in profile])
    m.add_loft(rings, closed_caps=True)


# =============================================================================
# 1. VP-78 TACTICAL SERVICE PISTOL (Sleek Chamfered Suppressed Sidearm + Laser)
# =============================================================================
def build_wpn_pistol():
    m = MeshBuilder()
    # Chamfered machined upper slide + ejection port bevel
    add_chamfered_bar(m, 0.0, 0.056, -0.085, 0.030, 0.036, 0.22, ch=0.006)
    add_chamfered_bar(m, 0.0, 0.070, -0.085, 0.022, 0.012, 0.20, ch=0.004)
    # Contoured lower polymer frame + dust cover
    add_chamfered_bar(m, 0.0, 0.028, -0.075, 0.028, 0.022, 0.20, ch=0.005)
    # Threaded cylindrical suppressor extending forward (-Z)
    add_barrel(m, 0.0, 0.054, -0.185, -0.355, 0.013, seg=18, ring_count=3)
    add_barrel(m, 0.0, 0.054, -0.350, -0.365, 0.011, seg=16)
    # Underbarrel tactical laser module
    add_chamfered_bar(m, 0.0, 0.010, -0.145, 0.022, 0.018, 0.068, ch=0.004)
    add_barrel(m, 0.0, 0.010, -0.175, -0.195, 0.006, seg=12)
    # Ergonomic angled grip + magwell flare
    add_chamfered_bar(m, 0.0, -0.044, 0.006, 0.027, 0.105, 0.042, ch=0.006, rot_x=15.0)
    add_chamfered_bar(m, 0.0, -0.098, 0.018, 0.030, 0.014, 0.048, ch=0.004, rot_x=15.0)
    # Trigger guard + trigger
    m.add_box(0.0, -0.004, -0.050, 0.010, 0.006, 0.052)
    m.add_box(0.0,  0.012, -0.074, 0.010, 0.030, 0.006)
    m.add_box(0.0,  0.011, -0.040, 0.006, 0.020, 0.006, rot_x=22.0)
    # Low-profile tritium combat sights
    m.add_box(-0.008, 0.080,  0.014, 0.005, 0.009, 0.012)
    m.add_box( 0.008, 0.080,  0.014, 0.005, 0.009, 0.012)
    m.add_box( 0.000, 0.081, -0.180, 0.004, 0.011, 0.012)
    m.write_obj("wpn_vp78_pistol.obj")


# =============================================================================
# 2. M41A PULSE RIFLE (Iconic Beveled Aliens Colonial Marine Pulse Rifle!)
# =============================================================================
def build_wpn_pulse_rifle():
    m = MeshBuilder()
    # Sleek beveled Colonial Marine armored receiver shroud
    add_chamfered_bar(m, 0.0, 0.055, -0.13, 0.058, 0.084, 0.42, ch=0.012)
    add_chamfered_bar(m, 0.0, 0.064, -0.32, 0.052, 0.066, 0.22, ch=0.010)
    # Sculpted side flank cheek ribs
    for side in (-1.0, 1.0):
        add_chamfered_bar(m, side * 0.031, 0.058, -0.14, 0.010, 0.042, 0.34, ch=0.003)
    # Iconic elevated carry handle bridge + low-profile holographic reflex sight
    add_chamfered_bar(m, 0.0, 0.114, -0.12, 0.032, 0.016, 0.30, ch=0.004)
    add_chamfered_bar(m, 0.0, 0.098,  0.02, 0.032, 0.028, 0.038, ch=0.004)
    add_chamfered_bar(m, 0.0, 0.098, -0.25, 0.032, 0.028, 0.042, ch=0.004)
    # Open reflex optic frame on top of carry handle
    m.add_box(-0.014, 0.134, -0.12, 0.004, 0.026, 0.048)
    m.add_box( 0.014, 0.134, -0.12, 0.004, 0.026, 0.048)
    m.add_box( 0.000, 0.147, -0.12, 0.032, 0.004, 0.048)
    # Digital ammo counter housing on left/right rear flank
    add_chamfered_bar(m, -0.034, 0.056, -0.02, 0.014, 0.030, 0.058, ch=0.003)
    # Fluted 10mm pulse barrel + slotted tactical compensator
    add_barrel(m, 0.0, 0.072, -0.40, -0.58, 0.014, seg=18, ring_count=6)
    add_chamfered_bar(m, 0.0, 0.072, -0.57, 0.026, 0.026, 0.052, ch=0.005)
    # Underslung 30mm grenade launcher tube + contoured ribbed pump foregrip!
    add_barrel(m, 0.0, 0.018, -0.12, -0.49, 0.020, seg=16, ring_count=8)
    add_chamfered_bar(m, 0.0, 0.012, -0.27, 0.046, 0.036, 0.16, ch=0.008)
    # 10mm caseless box magazine (angled forward)
    add_chamfered_bar(m, 0.0, -0.048, -0.11, 0.034, 0.135, 0.060, ch=0.006, rot_x=-8.0)
    # Contoured pistol grip + telescoping armored stock
    add_chamfered_bar(m, 0.0, -0.038,  0.04, 0.028, 0.105, 0.042, ch=0.006, rot_x=16.0)
    add_chamfered_bar(m, 0.0,  0.050,  0.16, 0.038, 0.062, 0.20,  ch=0.008)
    add_chamfered_bar(m, 0.0,  0.036,  0.26, 0.042, 0.104, 0.028, ch=0.006)
    m.write_obj("wpn_m41a_pulse.obj")


# =============================================================================
# 3. M37A2 TACTICAL COMBAT SHOTGUN (Heavy Machined Pump Breacher + Heatshield)
# =============================================================================
def build_wpn_shotgun():
    m = MeshBuilder()
    # Machined chamfered steel receiver
    add_chamfered_bar(m, 0.0, 0.048, -0.08, 0.046, 0.068, 0.25, ch=0.009)
    # 5 side-saddle 12ga shells on left flank
    for k in range(5):
        add_barrel(m, -0.028, 0.050, -0.01 - k * 0.026, -0.03 - k * 0.026, 0.008, seg=10)
    # Heavy smooth barrel + ventilated tubular heatshield + underbarrel magazine tube
    add_barrel(m, 0.0, 0.072, -0.17, -0.66, 0.016, seg=18)
    add_barrel(m, 0.0, 0.034, -0.17, -0.60, 0.014, seg=16)
    add_barrel(m, 0.0, 0.073, -0.20, -0.52, 0.021, seg=16, ring_count=10)
    # Contoured ribbed pump forend grip
    add_barrel(m, 0.0, 0.032, -0.24, -0.44, 0.027, seg=16, ring_count=7)
    # Slotted breacher muzzle choke
    add_chamfered_bar(m, 0.0, 0.072, -0.66, 0.030, 0.030, 0.052, ch=0.006)
    # Ghost ring rear sight + fiber bead front
    m.add_box(0.0, 0.092,  0.02, 0.022, 0.018, 0.018)
    m.add_box(0.0, 0.092, -0.63, 0.006, 0.014, 0.014)
    # Contoured grip + tactical stock
    add_chamfered_bar(m, 0.0, -0.038, 0.05, 0.030, 0.105, 0.042, ch=0.006, rot_x=18.0)
    add_chamfered_bar(m, 0.0,  0.038, 0.17, 0.038, 0.058, 0.22,  ch=0.008)
    add_chamfered_bar(m, 0.0,  0.024, 0.28, 0.042, 0.102, 0.028, ch=0.006)
    m.write_obj("wpn_m37_shotgun.obj")


# =============================================================================
# 4. K-90 TACTICAL PDW SMG (Sleek Compact Beveled Bullpup Submachine Gun)
# =============================================================================
def build_wpn_smg():
    m = MeshBuilder()
    # Sleek beveled compact PDW chassis
    add_chamfered_bar(m, 0.0, 0.048, -0.06, 0.044, 0.072, 0.32, ch=0.010)
    add_chamfered_bar(m, 0.0, 0.082, -0.10, 0.032, 0.014, 0.25, ch=0.004)
    # Sleek open holographic reflex optic window
    add_chamfered_bar(m, 0.0, 0.098, -0.08, 0.032, 0.012, 0.058, ch=0.003)
    m.add_box(-0.015, 0.118, -0.08, 0.004, 0.028, 0.050)
    m.add_box( 0.015, 0.118, -0.08, 0.004, 0.028, 0.050)
    m.add_box( 0.000, 0.132, -0.08, 0.034, 0.004, 0.050)
    # Fluted barrel + compact muzzle compensator
    add_barrel(m, 0.0, 0.054, -0.21, -0.37, 0.012, seg=16, ring_count=4)
    add_chamfered_bar(m, 0.0, 0.054, -0.36, 0.024, 0.026, 0.048, ch=0.005)
    # Vertical foregrip + high-cap stick magazine
    add_barrel(m, 0.0, -0.022, -0.18, -0.20, 0.014, seg=12)
    add_chamfered_bar(m, 0.0, -0.062, -0.08, 0.024, 0.135, 0.036, ch=0.005, rot_x=-12.0)
    # Thumbhole rear grip + shoulder brace
    add_chamfered_bar(m, 0.0, -0.034, 0.05, 0.028, 0.098, 0.040, ch=0.006, rot_x=15.0)
    add_chamfered_bar(m, 0.0,  0.032, 0.14, 0.034, 0.086, 0.075, ch=0.007)
    m.write_obj("wpn_k90_smg.obj")


# =============================================================================
# 5. M240 INCINERATOR FLAMETHROWER (Pressurized Napalm Tank + Pilot Nozzle!)
# =============================================================================
def build_wpn_flamethrower():
    m = MeshBuilder()
    # Heavy chamfered manifold receiver
    add_chamfered_bar(m, 0.0, 0.046, -0.14, 0.068, 0.076, 0.40, ch=0.012)
    # Twin cylindrical pressurized fuel canisters underneath & right flank
    add_barrel(m, 0.0, -0.038, -0.04, -0.34, 0.042, seg=20, ring_count=3)
    add_barrel(m, 0.050, 0.026, -0.02, -0.25, 0.022, seg=14)
    # Curved braided fuel feed pipe running into flame nozzle
    pipe = [(-0.040, 0.02, -0.06), (-0.052, 0.056, -0.24), (-0.038, 0.064, -0.44), (0.0, 0.058, -0.55)]
    m.add_tube_along_curve(pipe, [(0.010, 0.010)] * 4, seg=12)
    # Long ventilated flame projector lance + flared heat diffuser shroud
    add_barrel(m, 0.0, 0.058, -0.32, -0.66, 0.019, seg=18, ring_count=8)
    add_chamfered_bar(m, 0.0, 0.058, -0.66, 0.044, 0.046, 0.078, ch=0.009)
    # Pilot flame ignition wand underneath nozzle
    add_barrel(m, 0.0, 0.022, -0.48, -0.71, 0.006, seg=10)
    # Carry handle + grip + shoulder frame
    add_chamfered_bar(m, 0.0, 0.108, -0.15, 0.022, 0.014, 0.22, ch=0.004)
    m.add_box(0.0, 0.090, -0.05, 0.020, 0.030, 0.022)
    m.add_box(0.0, 0.090, -0.25, 0.020, 0.030, 0.022)
    add_chamfered_bar(m, 0.0, -0.040, 0.05, 0.030, 0.105, 0.044, ch=0.006, rot_x=16.0)
    add_chamfered_bar(m, 0.0,  0.040, 0.16, 0.044, 0.070, 0.16,  ch=0.009)
    m.write_obj("wpn_m240_flamer.obj")


# =============================================================================
# 6. X-09 HEAVY PLASMA CUTTER (Sleek Dead Space Style Triple-Emitter Energy Tool)
# =============================================================================
def build_wpn_plasma_cutter():
    m = MeshBuilder()
    # Sleek beveled industrial gunmetal/gold energy chassis
    add_chamfered_bar(m, 0.0, 0.045, -0.10, 0.054, 0.062, 0.26, ch=0.010)
    # Contoured twin emitter prongs with smooth bevels (iconic Plasma Cutter silhouette!)
    add_chamfered_bar(m, -0.046, 0.048, -0.27, 0.022, 0.034, 0.15, ch=0.005)
    add_chamfered_bar(m,  0.046, 0.048, -0.27, 0.022, 0.034, 0.15, ch=0.005)
    add_chamfered_bar(m,  0.000, 0.048, -0.22, 0.110, 0.020, 0.040, ch=0.005)
    # Central ribbed cylindrical plasma accelerator core
    add_barrel(m, 0.0, 0.048, -0.17, -0.34, 0.016, seg=16, ring_count=6)
    # Low-profile angled dorsal cooling vanes (sleek & flush, NOT chunky blocks!)
    for k in range(4):
        add_chamfered_bar(m, 0.0, 0.078, -0.03 - k * 0.038, 0.038, 0.007, 0.014, ch=0.002)
    # Cylindrical energy battery underneath + contoured grip + handguard
    add_barrel(m, 0.0, -0.004, -0.07, -0.20, 0.019, seg=16)
    add_chamfered_bar(m, 0.0, -0.042, 0.01, 0.028, 0.105, 0.044, ch=0.006, rot_x=16.0)
    m.add_box(0.0, -0.010, -0.05, 0.016, 0.008, 0.068)
    m.write_obj("wpn_x09_plasma.obj")


# =============================================================================
# 7. M42A ELECTROMAGNETIC SCOPE RAILGUN (Sleek Twin-Rail Precision Sniper!)
# =============================================================================
def build_wpn_railgun():
    m = MeshBuilder()
    # Sleek beveled sniper chassis + contoured stock
    add_chamfered_bar(m, 0.0, 0.048, -0.12, 0.050, 0.072, 0.42, ch=0.010)
    add_chamfered_bar(m, 0.0, 0.042,  0.20, 0.040, 0.066, 0.26, ch=0.008)
    add_chamfered_bar(m, 0.0, 0.028,  0.33, 0.044, 0.106, 0.030, ch=0.006)
    # Twin parallel beveled electromagnetic accelerator rails + glowing capacitor coils
    add_chamfered_bar(m, 0.0, 0.070, -0.56, 0.026, 0.018, 0.52, ch=0.004)
    add_chamfered_bar(m, 0.0, 0.034, -0.56, 0.026, 0.018, 0.52, ch=0.004)
    add_barrel(m, 0.0, 0.052, -0.32, -0.78, 0.009, seg=14, ring_count=10)
    for k in range(6):
        add_chamfered_bar(m, 0.0, 0.052, -0.36 - k * 0.076, 0.038, 0.056, 0.018, ch=0.004)
    # Precision optical sniper scope tube + flared objective bell + rings
    add_barrel(m, 0.0, 0.118,  0.04, -0.22, 0.019, seg=18)
    add_barrel(m, 0.0, 0.118, -0.22, -0.30, 0.026, seg=18)
    m.add_box(0.0, 0.094, -0.04, 0.022, 0.026, 0.020)
    m.add_box(0.0, 0.094, -0.17, 0.022, 0.026, 0.020)
    # High-voltage mag + grip + folded twin bipod tubes
    add_chamfered_bar(m, 0.0, -0.032, -0.14, 0.036, 0.092, 0.084, ch=0.006)
    add_chamfered_bar(m, 0.0, -0.040,  0.04, 0.028, 0.105, 0.042, ch=0.006, rot_x=16.0)
    add_barrel(m, -0.028, 0.010, -0.42, -0.64, 0.007, seg=10)
    add_barrel(m,  0.028, 0.010, -0.42, -0.64, 0.007, seg=10)
    m.write_obj("wpn_m42_railgun.obj")


# =============================================================================
# 8. M-9 VIBRO-COMBAT KNIFE (Electrified Tactical Tanto Blade)
# =============================================================================
def build_wpn_knife():
    m = MeshBuilder()
    # Knurled cylindrical tactical handle + pommel + beveled crossguard
    add_barrel(m, 0.0, 0.0, 0.10, -0.04, 0.016, seg=16, ring_count=6)
    add_chamfered_bar(m, 0.0, 0.0,    0.105, 0.032, 0.032, 0.016, ch=0.005)
    add_chamfered_bar(m, 0.0, 0.004, -0.045, 0.014, 0.062, 0.016, ch=0.003)
    # Sleek tapered tanto blade
    blade = [(0.0, 0.004, -0.05), (0.0, 0.006, -0.18), (0.0, 0.010, -0.27), (0.0, 0.018, -0.33)]
    m.add_tube_along_curve(blade, [(0.005, 0.022), (0.004, 0.021), (0.003, 0.016), (0.001, 0.002)], seg=8)
    m.write_obj("wpn_combat_knife.obj")


# =============================================================================
# 9. M40 HEDP FRAG GRENADE (Throwable Parabolic Explosive)
# =============================================================================
def build_wpn_grenade():
    m = MeshBuilder()
    pts = [(0, -0.06, 0), (0, -0.03, 0), (0, 0.0, 0), (0, 0.03, 0), (0, 0.06, 0)]
    rads = [(0.022, 0.022), (0.040, 0.040), (0.044, 0.044), (0.038, 0.038), (0.020, 0.020)]
    m.add_tube_along_curve(pts, rads, seg=14, rib_amp=0.08, rib_cycles=6)
    m.add_box(0.0, 0.072, 0.0, 0.026, 0.024, 0.026) # fuse cap
    m.add_box(0.024, 0.042, 0.0, 0.008, 0.072, 0.016, rot_z=-12.0) # spoon lever
    m.write_obj("wpn_m40_grenade.obj")


# =============================================================================
# 10. OVOMORPH XENOMORPH EGG + HIVE BIOMASS CLUSTER + ARCHITECTURAL KIT
# =============================================================================
def build_xeno_egg():
    """Leathery ribbed Xenomorph Ovomorph egg with 4 crown petals (0.95m tall)."""
    m = MeshBuilder()
    pts = []
    rads = []
    for i in range(14):
        t = i / 13.0
        y = t * 0.92
        # Pear-shaped organic egg profile
        r = 0.16 + 0.24 * math.sin(t * math.pi * 0.88) * (1.12 - 0.35 * t)
        pts.append((0.0, y, 0.0))
        rads.append((r, r))
    m.add_tube_along_curve(pts, rads, seg=16, rib_amp=0.08, rib_cycles=7.0)
    # 4 fleshy crown petals curving slightly open at top
    for k in range(4):
        ang = k * math.pi * 0.5 + 0.35
        ca, sa = math.cos(ang), math.sin(ang)
        petal = [
            (ca * 0.14, 0.78, sa * 0.14),
            (ca * 0.18, 0.89, sa * 0.18),
            (ca * 0.13, 0.98, sa * 0.13),
        ]
        m.add_tube_along_curve(petal, [(0.065, 0.045), (0.055, 0.036), (0.022, 0.016)], seg=8)
    # Base root tendrils anchoring egg cleanly to floor (no floating!)
    for k in range(6):
        ang = k * (math.tau / 6.0)
        ca, sa = math.cos(ang), math.sin(ang)
        root = [(ca * 0.18, 0.14, sa * 0.18), (ca * 0.34, 0.04, sa * 0.34), (ca * 0.46, 0.01, sa * 0.46)]
        m.add_tube_along_curve(root, [(0.042, 0.036), (0.030, 0.022), (0.012, 0.010)], seg=8)
    m.write_obj("xeno_egg.obj")


def build_hive_cluster():
    """Giger biomechanical wall/corner alien hive resin rib tendril cluster."""
    m = MeshBuilder()
    for k in range(7):
        ang = -0.9 + k * 0.30
        pts = [
            (math.sin(ang) * 0.15, 0.0, 0.0),
            (math.sin(ang) * 0.42, 0.75 + (k % 3) * 0.18, 0.22 + 0.10 * math.cos(k)),
            (math.sin(ang) * 0.72, 1.55 + (k % 2) * 0.22, 0.14),
            (math.sin(ang) * 0.85, 2.35, 0.04),
        ]
        m.add_tube_along_curve(pts, [(0.11, 0.09), (0.085, 0.075), (0.065, 0.055), (0.035, 0.03)], seg=10, rib_amp=0.18, rib_cycles=11.0)
    # Cross-webbing organic struts
    for ry in (0.45, 1.10, 1.75):
        bar = [(-0.75, ry, 0.08), (-0.25, ry + 0.12, 0.24), (0.25, ry - 0.08, 0.22), (0.75, ry + 0.04, 0.08)]
        m.add_tube_along_curve(bar, [(0.04, 0.04), (0.06, 0.055), (0.055, 0.05), (0.038, 0.038)], seg=8, rib_amp=0.14, rib_cycles=8.0)
    m.write_obj("xeno_hive_cluster.obj")


def build_hvac_duct():
    """Overhead industrial flanged ventilation duct section (3.2m span) with louver grille."""
    m = MeshBuilder()
    m.add_box(0.0, 0.0, 0.0, 0.68, 0.44, 3.20)
    # Bolted connecting flange collars along duct
    for zf in (-1.55, -0.52, 0.52, 1.55):
        m.add_box(0.0, 0.0, zf, 0.78, 0.54, 0.08)
    # Overhead steel hanger brackets up to ceiling
    for zf in (-1.1, 1.1):
        m.add_box(-0.36, 0.32, zf, 0.04, 0.45, 0.06)
        m.add_box( 0.36, 0.32, zf, 0.04, 0.45, 0.06)
    # Vent grille slats on bottom face
    for zv in range(-4, 5):
        m.add_box(0.0, -0.23, zv * 0.11, 0.48, 0.03, 0.04, rot_x=28.0)
    m.write_obj("xeno_hvac_duct.obj")


def build_gun_rack():
    """Colonial Marine tactical wall armory gun rack with armored frame."""
    m = MeshBuilder()
    m.add_box(0.0, 1.05, 0.0, 1.45, 2.10, 0.16) # back steel plate
    m.add_box(-0.70, 1.05, 0.22, 0.08, 2.10, 0.44)
    m.add_box( 0.70, 1.05, 0.22, 0.08, 2.10, 0.44)
    m.add_box(0.0, 0.08, 0.22, 1.45, 0.16, 0.44) # base plinth
    m.add_box(0.0, 2.06, 0.22, 1.45, 0.10, 0.44) # header hood
    # Weapon retention bars & lower ammo shelf
    m.add_box(0.0, 0.62, 0.24, 1.36, 0.06, 0.38)
    m.add_box(0.0, 1.32, 0.18, 1.36, 0.05, 0.12)
    m.add_box(0.0, 1.66, 0.18, 1.36, 0.05, 0.12)
    m.write_obj("xeno_gun_rack.obj")


def build_surgical_lamp():
    """Articulated overhead Med-Bay surgical light rig."""
    m = MeshBuilder()
    m.add_cylinder(0.0, 0.55, 0.0, 0.16, 0.18, 0.12, seg=14) # ceiling mount
    m.add_cylinder(0.0, 0.10, 0.0, 0.045, 0.045, 0.48, seg=10) # central boom
    # Dual articulated surgical dish heads
    for sx, rx in ((-0.36, -16.0), (0.36, 16.0)):
        m.add_box(sx * 0.5, 0.12, 0.0, 0.42, 0.045, 0.045)
        m.add_cylinder(sx, -0.02, 0.0, 0.24, 0.16, 0.11, seg=16)
    m.write_obj("xeno_surgical_lamp.obj")


def build_upgraded_shuttle():
    """High-detail multi-part Escape Shuttle USCSS NARCISSUS (replacing plain lump!)."""
    m = MeshBuilder()
    # Sleek tapered main fuselage hull (6.4m long, resting on landing gear at Y=0!)
    hull_pts = [
        (0.0, 1.35, -3.10),
        (0.0, 1.38, -1.80),
        (0.0, 1.42,  0.00),
        (0.0, 1.36,  1.90),
        (0.0, 1.15,  3.15),
        (0.0, 0.96,  3.65),
    ]
    hull_rads = [
        (1.05, 0.72),
        (1.42, 0.92),
        (1.52, 0.98),
        (1.32, 0.85),
        (0.84, 0.56),
        (0.32, 0.24),
    ]
    m.add_tube_along_curve(hull_pts, hull_rads, seg=18, flatten_bottom=0.38)

    # Armored cockpit bridge brow & angled forward viewport fairing
    m.add_box(0.0, 1.88, 1.65, 1.55, 0.48, 1.75, rot_x=14.0)
    m.add_box(0.0, 2.02, 0.45, 1.68, 0.36, 1.60)
    # Dorsal docking airlock hatch ring
    m.add_cylinder(0.0, 2.18, -0.65, 0.62, 0.56, 0.24, seg=18)

    # Swept stub delta wings + twin heavy fusion engine nacelles + exhaust bells!
    for side in (-1.0, 1.0):
        # Swept wing fairing
        m.add_box(side * 1.95, 1.12, -0.95, 1.65, 0.24, 2.55, rot_y=side * -14.0)
        # Wingtip vertical stabilizer fin
        m.add_box(side * 2.72, 1.55, -1.65, 0.14, 1.10, 1.45, rot_z=side * -12.0)
        # Cylindrical outer fusion thruster nacelle
        add_barrel(m, side * 1.95, 1.28, -0.25, -3.15, 0.46, seg=18, ring_count=4)
        # Flared main engine exhaust nozzle bell
        noz_pts = [(side * 1.95, 1.28, -3.10), (side * 1.95, 1.28, -3.62)]
        m.add_tube_along_curve(noz_pts, [(0.34, 0.34), (0.48, 0.48)], seg=16)
        # Heavy hydraulic landing skids touching Y=0.0 cleanly!
        m.add_box(side * 1.15, 0.10, 0.20, 0.34, 0.18, 4.10) # ground skid
        m.add_box(side * 1.15, 0.48,  1.50, 0.16, 0.72, 0.20, rot_z=side * 12.0)
        m.add_box(side * 1.15, 0.48, -1.40, 0.16, 0.72, 0.20, rot_z=side * 12.0)

    # Center twin ventral maneuvering thrusters & rear tail stabilizer
    add_barrel(m, -0.45, 1.22, -2.80, -3.55, 0.28, seg=14)
    add_barrel(m,  0.45, 1.22, -2.80, -3.55, 0.28, seg=14)
    # Forward boarding ramp lowered cleanly to deck floor on -X side!
    m.add_box(-1.62, 0.36, 1.35, 1.15, 0.10, 1.20, rot_z=30.0)
    m.write_obj("xeno_shuttle_pod.obj")


if __name__ == "__main__":
    build_wpn_pistol()
    build_wpn_pulse_rifle()
    build_wpn_shotgun()
    build_wpn_smg()
    build_wpn_flamethrower()
    build_wpn_plasma_cutter()
    build_wpn_railgun()
    build_wpn_knife()
    build_wpn_grenade()
    build_xeno_egg()
    build_hive_cluster()
    build_hvac_duct()
    build_gun_rack()
    build_surgical_lamp()
    build_upgraded_shuttle()
    print("All 8 weapons + grenade + alien egg + hive + shuttle + architectural 3D meshes generated!")
