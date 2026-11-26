"""
Generate bespoke high-resolution horror decals, aged parchment UI texture,
Victorian parlor rug, and decayed Matron horror character skin for
THE BLACKWOOD HOUSE (HELA Engine).
"""
import os
import math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "textures", "blackwood")
os.makedirs(OUT_DIR, exist_ok=True)


def fbm_noise(h, w, scales=(4, 8, 16, 32, 64), seed=42):
    rng = np.random.default_rng(seed)
    acc = np.zeros((h, w), dtype=np.float32)
    weight = 1.0
    total_w = 0.0
    for s in scales:
        gh = max(2, h // s)
        gw = max(2, w // s)
        grid = rng.random((gh, gw), dtype=np.float32)
        img = Image.fromarray((grid * 255).astype(np.uint8), mode="L").resize((w, h), Image.Resampling.BICUBIC)
        acc += (np.asarray(img, dtype=np.float32) / 255.0) * weight
        total_w += weight
        weight *= 0.52
    return acc / max(total_w, 1e-6)


def make_blood_pool():
    H, W = 1024, 1024
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    nx = (xx - W * 0.5) / (W * 0.45)
    ny = (yy - H * 0.5) / (H * 0.45)
    n1 = fbm_noise(H, W, (16, 32, 64, 128), seed=101)
    n2 = fbm_noise(H, W, (8, 16, 32, 64), seed=202)
    dist = np.sqrt((nx * 1.08) ** 2 + (ny * 0.94) ** 2) + (n1 - 0.5) * 0.42 + (n2 - 0.5) * 0.16

    # Main coagulated pool
    alpha = np.clip((0.68 - dist) * 5.2, 0.0, 1.0)
    # Add satellite splatter drops
    rng = np.random.default_rng(77)
    for _ in range(95):
        ang = rng.uniform(0, 2 * math.pi)
        rad = rng.uniform(0.45, 0.92)
        cx = W * 0.5 + math.cos(ang) * rad * W * 0.45
        cy = H * 0.5 + math.sin(ang) * rad * H * 0.45
        r = rng.uniform(3.5, 22.0)
        stretch = rng.uniform(1.0, 2.6)
        dx = (xx - cx) * math.cos(ang) + (yy - cy) * math.sin(ang)
        dy = -(xx - cx) * math.sin(ang) + (yy - cy) * math.cos(ang)
        d = np.sqrt((dx / stretch) ** 2 + dy ** 2)
        drop = np.clip((r - d) / max(r * 0.35, 1.0), 0.0, 1.0) * rng.uniform(0.65, 1.0)
        alpha = np.maximum(alpha, drop)

    # Dark arterial core -> oxidized crimson-brown edge
    core = np.clip((0.52 - dist) * 3.0, 0.0, 1.0)
    r = (0.34 - 0.20 * core + 0.08 * n2) * 255.0
    g = (0.025 + 0.015 * (1.0 - core)) * 255.0
    b = (0.020 + 0.010 * (1.0 - core)) * 255.0
    a = np.clip(alpha * (0.82 + 0.18 * n2), 0.0, 0.94) * 255.0

    rgba = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255), np.clip(a, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(os.path.join(OUT_DIR, "decal_blood_pool.png"))


def make_blood_drag():
    H, W = 1024, 1024
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    u = xx / W
    v = yy / H
    n1 = fbm_noise(H, W, (12, 24, 64, 128), seed=303)
    n2 = fbm_noise(H, W, (4, 12, 32), seed=404)

    # 4 smeared drag streaks running vertically with fading trail
    streaks = np.zeros((H, W), dtype=np.float32)
    for cx, width, phase in [(0.34, 0.065, 0.2), (0.45, 0.085, 1.4), (0.57, 0.075, 2.7), (0.67, 0.055, 4.1)]:
        wobble = np.sin(v * 7.0 + phase) * 0.022 + (n1 - 0.5) * 0.05
        d = np.abs(u - (cx + wobble)) / width
        streak = np.clip(1.0 - d, 0.0, 1.0) ** 1.6
        streaks = np.maximum(streaks, streak)

    # Taper smoothly at both ends (strongest near v=0.15, fading toward v=0.95)
    taper = np.clip(v * 5.0, 0.0, 1.0) * np.clip((1.0 - v) * 1.45, 0.0, 1.0)
    alpha = streaks * taper * np.clip(0.35 + n2 * 0.95, 0.0, 1.0)
    alpha = np.clip(alpha * 0.88, 0.0, 0.88)

    r = (0.28 + 0.12 * n2) * 255.0
    g = (0.022 + 0.015 * n1) * 255.0
    b = (0.018 + 0.012 * n1) * 255.0
    rgba = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255), np.clip(alpha * 255.0, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(os.path.join(OUT_DIR, "decal_blood_drag.png"))


def make_blood_handprint():
    H, W = 512, 512
    mask = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(mask)
    # Palm
    d.ellipse((185, 235, 340, 385), fill=225)
    d.polygon([(195, 275), (332, 260), (315, 395), (210, 395)], fill=230)
    # 5 fingers + downward desperate smear trails
    fingers = [
        ((155, 285), (195, 315), 18),  # thumb
        ((198, 125), (215, 258), 16),  # index
        ((244, 102), (252, 248), 17),  # middle
        ((290, 118), (288, 252), 16),  # ring
        ((332, 158), (320, 265), 14),  # pinky
    ]
    for (x0, y0), (x1, y1), rad in fingers:
        d.line([(x0, y0), (x1, y1)], fill=235, width=rad * 2)
        d.ellipse((x0 - rad, y0 - rad, x0 + rad, y0 + rad), fill=235)
        # downward drag streaks from fingertips
        for k in range(1, 5):
            fade = max(0, 145 - k * 32)
            d.line([(x0, y0 + k * 28), (x0 + 4, y0 + k * 28 + 38)], fill=fade, width=max(5, rad - k * 2))

    # Downward palm smears
    for sx in range(200, 330, 18):
        d.line([(sx, 360), (sx + 6, 485)], fill=125, width=10)

    mask = mask.filter(ImageFilter.GaussianBlur(radius=3.5))
    m_arr = np.asarray(mask, dtype=np.float32) / 255.0
    n = fbm_noise(H, W, (4, 8, 24, 48), seed=505)
    alpha = np.clip(m_arr * (0.45 + 0.85 * n), 0.0, 0.92)
    r = (0.31 + 0.10 * n) * 255.0
    g = (0.02 + 0.015 * n) * 255.0
    b = (0.018 + 0.012 * n) * 255.0
    rgba = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255), np.clip(alpha * 255.0, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(os.path.join(OUT_DIR, "decal_blood_handprint.png"))


def make_warning_scrawl(filename, lines, seed=606):
    H, W = 512, 1024
    mask = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(mask)
    font = None
    for fpath in [
        r"C:\Windows\Fonts\segoesc.ttf",
        r"C:\Windows\Fonts\chiller.ttf",
        r"C:\Windows\Fonts\georgia.ttf",
        r"C:\Windows\Fonts\times.ttf",
    ]:
        if os.path.exists(fpath):
            try:
                font = ImageFont.truetype(fpath, 102)
                break
            except Exception:
                pass
    if font is None:
        font = ImageFont.load_default()

    rng = np.random.default_rng(seed)
    y = 75 if len(lines) > 1 else 170
    for txt in lines:
        bbox = d.textbbox((0, 0), txt, font=font)
        tw = bbox[2] - bbox[0]
        x = (W - tw) // 2
        # Draw jagged multi-pass frantic writing
        for ox, oy, val in [(-3, -2, 180), (2, 3, 210), (0, 0, 250)]:
            d.text((x + ox, y + oy), txt, fill=val, font=font)
        # Blood drips descending from letters
        for _ in range(28):
            dx = int(rng.uniform(x + 15, x + max(tw - 15, 20)))
            dy0 = int(y + rng.uniform(55, 95))
            dlen = int(rng.uniform(35, 140))
            d.line([(dx, dy0), (dx + int(rng.uniform(-4, 4)), min(H - 12, dy0 + dlen))], fill=165, width=int(rng.uniform(3, 7)))
        y += 160

    mask = mask.filter(ImageFilter.GaussianBlur(radius=1.6))
    m_arr = np.asarray(mask, dtype=np.float32) / 255.0
    n = fbm_noise(H, W, (4, 12, 32), seed=seed + 17)
    alpha = np.clip(m_arr * (0.52 + 0.72 * n), 0.0, 0.94)
    r = (0.34 + 0.14 * n) * 255.0
    g = (0.025 + 0.015 * n) * 255.0
    b = (0.020 + 0.010 * n) * 255.0
    rgba = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255), np.clip(alpha * 255.0, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(os.path.join(OUT_DIR, filename))


def make_water_grime():
    H, W = 1024, 1024
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    nx = (xx - W * 0.5) / (W * 0.48)
    ny = (yy - H * 0.5) / (H * 0.48)
    n1 = fbm_noise(H, W, (12, 24, 64, 128), seed=707)
    n2 = fbm_noise(H, W, (4, 8, 16, 32), seed=808)
    dist = np.sqrt(nx ** 2 + ny ** 2) + (n1 - 0.5) * 0.55
    alpha = np.clip((0.80 - dist) * 2.4, 0.0, 1.0) * np.clip(0.35 + n2 * 0.85, 0.0, 1.0) * 0.72
    r = (0.07 + 0.05 * n1) * 255.0
    g = (0.08 + 0.05 * n2) * 255.0
    b = (0.055 + 0.03 * n1) * 255.0
    rgba = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255), np.clip(alpha * 255.0, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(os.path.join(OUT_DIR, "decal_water_grime.png"))


def make_claw_scratches():
    H, W = 512, 512
    mask = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(mask)
    # 4 deep diagonal gouges
    for idx, off in enumerate([-72, -24, 24, 70]):
        pts = []
        for t in range(0, 21):
            f = t / 20.0
            px = int(85 + f * 330 + off * 0.45 + math.sin(f * 5.0 + idx) * 6.0)
            py = int(95 + f * 315 - off * 0.65)
            pts.append((px, py))
        for k in range(len(pts) - 1):
            taper = math.sin((k + 0.5) / len(pts) * math.pi)
            w = max(2, int(11 * taper))
            d.line([pts[k], pts[k + 1]], fill=int(240 * taper), width=w)
    mask = mask.filter(ImageFilter.GaussianBlur(radius=1.2))
    m_arr = np.asarray(mask, dtype=np.float32) / 255.0
    n = fbm_noise(H, W, (4, 8, 16), seed=909)
    alpha = np.clip(m_arr * (0.7 + 0.5 * n), 0.0, 0.92)
    r = (0.14 + 0.06 * n) * 255.0
    g = (0.07 + 0.03 * n) * 255.0
    b = (0.04 + 0.02 * n) * 255.0
    rgba = np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255), np.clip(alpha * 255.0, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(os.path.join(OUT_DIR, "decal_claw_scratches.png"))


def make_matron_horror_skin():
    """Decayed, soot-stained mourning cloth & pallid blood-streaked skin for Granny_Matron."""
    H, W = 1024, 1024
    n1 = fbm_noise(H, W, (8, 16, 32, 64, 128), seed=1111)
    n2 = fbm_noise(H, W, (4, 8, 16, 32), seed=1212)
    n3 = fbm_noise(H, W, (2, 4, 8), seed=1313)

    # Fine decayed fabric cross-weave
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    weave = (np.sin(xx * 0.85) * 0.5 + 0.5) * 0.06 + (np.sin(yy * 0.85) * 0.5 + 0.5) * 0.06

    # Ashen corpse-charcoal & decayed bone mottling
    base_r = 0.19 + 0.14 * n1 - 0.08 * n2 + weave
    base_g = 0.17 + 0.12 * n1 - 0.07 * n2 + weave * 0.9
    base_b = 0.16 + 0.10 * n1 - 0.05 * n2 + weave * 0.85

    # Dried blood blotches & grim vertical streaks
    blood_mask = np.clip((n2 - 0.58) * 3.8, 0.0, 1.0) * np.clip(0.4 + 0.6 * n3, 0.0, 1.0)
    vein_mask = np.clip((0.52 - np.abs(n1 - 0.5) * 14.0), 0.0, 1.0) * 0.35

    r = base_r * (1.0 - blood_mask * 0.72) + 0.24 * blood_mask - 0.08 * vein_mask
    g = base_g * (1.0 - blood_mask * 0.88) + 0.02 * blood_mask - 0.07 * vein_mask
    b = base_b * (1.0 - blood_mask * 0.88) + 0.02 * blood_mask - 0.04 * vein_mask

    rgb = np.stack([np.clip(r * 255, 0, 255), np.clip(g * 255, 0, 255), np.clip(b * 255, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgb, mode="RGB").save(os.path.join(OUT_DIR, "matron_horror_skin.png"))


def make_parchment_diary():
    """Full-screen aged water-stained sepia parchment texture for Diary/Note Reader."""
    H, W = 1024, 1024
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    u = xx / W
    v = yy / H
    n1 = fbm_noise(H, W, (16, 32, 64, 128), seed=1414)
    n2 = fbm_noise(H, W, (4, 8, 16, 32), seed=1515)

    # Edge burn / darkening vignette
    ex = np.minimum(u, 1.0 - u)
    ey = np.minimum(v, 1.0 - v)
    edge = np.clip(np.minimum(ex, ey) * 9.5 + (n1 - 0.5) * 0.35, 0.0, 1.0)
    burn = edge ** 0.55

    # Faint antique ruled horizontal notebook lines
    rule = ((np.sin(v * 32.0 * math.pi) > 0.965) & (v > 0.14) & (v < 0.88) & (u > 0.08) & (u < 0.92)).astype(np.float32) * 0.06

    # Dried blood thumbprint smudge in lower-right corner
    bd = np.sqrt(((u - 0.84) * 1.15) ** 2 + ((v - 0.82) * 0.95) ** 2) + (n2 - 0.5) * 0.07
    smudge = np.clip((0.11 - bd) * 9.0, 0.0, 1.0) * 0.55

    r = (0.76 - 0.16 * n1 - 0.06 * n2 - rule) * (0.42 + 0.58 * burn)
    g = (0.67 - 0.18 * n1 - 0.07 * n2 - rule) * (0.36 + 0.64 * burn)
    b = (0.50 - 0.16 * n1 - 0.06 * n2 - rule) * (0.30 + 0.70 * burn)

    r = r * (1.0 - smudge) + 0.30 * smudge
    g = g * (1.0 - smudge) + 0.04 * smudge
    b = b * (1.0 - smudge) + 0.03 * smudge

    # Irregular aged alpha border
    a = np.clip((np.minimum(ex, ey) * 28.0 + (n2 - 0.5) * 0.55), 0.0, 1.0) * 0.97

    rgba = np.stack([np.clip(r * 255, 0, 255), np.clip(g * 255, 0, 255), np.clip(b * 255, 0, 255), np.clip(a * 255, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(os.path.join(OUT_DIR, "parchment_diary.png"))


def make_victorian_rug():
    """Faded blood-maroon & tarnished antique gold Victorian hallway/parlor rug."""
    H, W = 1024, 1024
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    u = xx / W
    v = yy / H
    n1 = fbm_noise(H, W, (8, 16, 32, 64), seed=1616)
    n2 = fbm_noise(H, W, (2, 4, 8), seed=1717)

    # Ornate rectangular border bands
    dx = np.abs(u - 0.5) * 2.0
    dy = np.abs(v - 0.5) * 2.0
    m = np.maximum(dx, dy)
    gold_border = (((m > 0.74) & (m < 0.80)) | ((m > 0.84) & (m < 0.88))).astype(np.float32)
    outer_dark = (m >= 0.88).astype(np.float32)
    # Diamond center medallion
    diamond = np.abs(u - 0.5) * 2.1 + np.abs(v - 0.5) * 1.4
    medallion = ((diamond < 0.42) & (diamond > 0.34)).astype(np.float32)
    orn = np.clip(gold_border + medallion * 0.85, 0.0, 1.0)
    # Fine woven filigree inside border
    filigree = (np.sin(u * 60.0) * np.cos(v * 60.0) > 0.35).astype(np.float32) * 0.12

    # Base faded deep burgundy + soot wear
    wear = 0.55 + 0.45 * n1
    r = (0.28 + filigree * 0.4) * (1.0 - orn) + 0.54 * orn
    g = (0.06 + filigree * 0.15) * (1.0 - orn) + 0.42 * orn
    b = (0.055 + filigree * 0.12) * (1.0 - orn) + 0.18 * orn

    r = (r * (1.0 - outer_dark * 0.65)) * wear - 0.05 * n2
    g = (g * (1.0 - outer_dark * 0.65)) * wear - 0.04 * n2
    b = (b * (1.0 - outer_dark * 0.65)) * wear - 0.03 * n2

    rgb = np.stack([np.clip(r * 255, 0, 255), np.clip(g * 255, 0, 255), np.clip(b * 255, 0, 255)], axis=-1).astype(np.uint8)
    Image.fromarray(rgb, mode="RGB").save(os.path.join(OUT_DIR, "rug_victorian.png"))


if __name__ == "__main__":
    make_blood_pool()
    make_blood_drag()
    make_blood_handprint()
    make_warning_scrawl("decal_warning_hears.png", ["SHE HEARS YOU", "DO NOT RUN"], seed=606)
    make_warning_scrawl("decal_warning_getout.png", ["GET OUT"], seed=619)
    make_water_grime()
    make_claw_scratches()
    make_matron_horror_skin()
    make_parchment_diary()
    make_victorian_rug()
    print("Generated all 10 Blackwood horror textures in:", OUT_DIR)
