#!/usr/bin/env python3
"""
Download verified 1K Poly Haven Sci-Fi / Industrial PBR textures & models for
USCSS ACHERON // SUB-LEVEL 04 and author triplanar HELA PBR materials (xl_*.hela_mat).
"""
import json
import os
import urllib.request

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
TEX_ROOT = os.path.join(ROOT, "assets", "textures", "polyhaven")
MAT_ROOT = os.path.join(ROOT, "assets", "materials")
os.makedirs(TEX_ROOT, exist_ok=True)
os.makedirs(MAT_ROOT, exist_ok=True)

HEADERS = {"User-Agent": "HelaEngine-XenolabBuilder/1.0"}


def fetch_json(url):
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=20) as resp:
        return json.loads(resp.read().decode("utf-8"))


def download_file(url, dest):
    if os.path.exists(dest) and os.path.getsize(dest) > 512:
        return True
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=30) as resp:
        data = resp.read()
    with open(dest, "wb") as f:
        f.write(data)
    return True


def download_polyhaven_texture(asset_id):
    out_dir = os.path.join(TEX_ROOT, asset_id)
    diff_path = os.path.join(out_dir, f"{asset_id}_diff.jpg")
    nor_path = os.path.join(out_dir, f"{asset_id}_nor.jpg")
    rough_path = os.path.join(out_dir, f"{asset_id}_rough.jpg")
    if os.path.exists(diff_path) and os.path.exists(nor_path):
        print(f"  [CACHED] {asset_id}")
        return diff_path, nor_path, rough_path if os.path.exists(rough_path) else ""

    info = fetch_json(f"https://api.polyhaven.com/files/{asset_id}")
    # Diffuse
    diff_url = None
    for key in ("Diffuse", "diff", "albedo"):
        if key in info and "1k" in info[key]:
            d1k = info[key]["1k"]
            diff_url = (d1k.get("jpg") or d1k.get("png") or {}).get("url")
            if diff_url:
                break
    # Normal GL
    nor_url = None
    for key in ("nor_gl", "Normal"):
        if key in info and "1k" in info[key]:
            n1k = info[key]["1k"]
            nor_url = (n1k.get("jpg") or n1k.get("png") or {}).get("url")
            if nor_url:
                break
    # Roughness
    rough_url = None
    for key in ("Rough", "rough"):
        if key in info and "1k" in info[key]:
            r1k = info[key]["1k"]
            rough_url = (r1k.get("jpg") or r1k.get("png") or {}).get("url")
            if rough_url:
                break

    if not diff_url:
        print(f"  [SKIP] {asset_id} (no 1k diffuse)")
        return None
    download_file(diff_url, diff_path)
    if nor_url:
        download_file(nor_url, nor_path)
    if rough_url:
        download_file(rough_url, rough_path)
    print(f"  [OK] Downloaded 1K PBR texture: {asset_id}")
    return diff_path, nor_path if os.path.exists(nor_path) else "", rough_path if os.path.exists(rough_path) else ""


def write_mat(mat_name, albedo_rel, normal_rel, base_color=(1.0, 1.0, 1.0),
              metallic=0.25, roughness=0.45, uv_scale=1.0, clear_coat=0.0, emissive=0.0, triplanar=1):
    """Write .hela_mat WITHOUT orm_map so triplanar world-space mapping works with zero UV stretching."""
    path = os.path.join(MAT_ROOT, f"{mat_name}.hela_mat")
    lines = [
        "# HELA Material Asset v2.0",
        f"NAME {mat_name}",
        f"ALBEDO_MAP {albedo_rel}",
        f"NORMAL_MAP {normal_rel if normal_rel else 'none'}",
        "ORM_MAP none",
        f"BASE_COLOR {base_color[0]:.3f} {base_color[1]:.3f} {base_color[2]:.3f}",
        f"METALLIC {metallic:.3f}",
        f"ROUGHNESS {roughness:.3f}",
        "AO 1.000",
        f"EMISSIVE {emissive:.3f}",
        f"UV_SCALE {uv_scale:.3f} {uv_scale:.3f}",
        f"TRIPLANAR {triplanar}",
        f"CLEAR_COAT {clear_coat:.3f}",
        "CLEAR_COAT_ROUGHNESS 0.120",
    ]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"  [MAT] {mat_name}.hela_mat")


def main():
    wanted = ["metal_plate", "metal_grate_rusty", "corrugated_iron_02", "dark_wooden_planks"]
    downloaded = {}
    for aid in wanted:
        try:
            res = download_polyhaven_texture(aid)
            if res:
                downloaded[aid] = res
        except Exception as exc:
            print(f"  [WARN] {aid}: {exc}")

    # Fall back cleanly to already-installed industrial Poly Haven textures if any remote fetch skipped
    def pick(aid, fb_dir, fb_diff, fb_nor):
        if aid in downloaded:
            d, n, _ = downloaded[aid]
            return os.path.relpath(d, ROOT).replace("\\", "/"), (os.path.relpath(n, ROOT).replace("\\", "/") if n else "")
        return f"assets/textures/polyhaven/{fb_dir}/{fb_diff}", f"assets/textures/polyhaven/{fb_dir}/{fb_nor}"

    mp_d, mp_n = pick("metal_plate", "rusty_metal_02", "rusty_metal_02_diff.jpg", "rusty_metal_02_nor.jpg")
    gr_d, gr_n = pick("metal_grate_rusty", "rusty_corrugated_iron", "rusty_corrugated_iron_diff.jpg", "rusty_corrugated_iron_nor.jpg")
    ci_d, ci_n = pick("corrugated_iron_02", "rusty_corrugated_iron", "rusty_corrugated_iron_diff.jpg", "rusty_corrugated_iron_nor.jpg")

    # Author cohesive Alien: Isolation x RE2 NEST PBR material palette!
    # Painted industrial satin steel (metallic 0.18..0.34) preserves rich diffuse readability
    # under dramatic local horror pool lights while keeping crisp wet specular rim highlights!
    write_mat("xl_bulkhead_steel", mp_d, mp_n, base_color=(0.64, 0.70, 0.76), metallic=0.26, roughness=0.44, uv_scale=0.55)
    write_mat("xl_bulkhead_rib", mp_d, mp_n, base_color=(0.40, 0.45, 0.50), metallic=0.34, roughness=0.38, uv_scale=0.75)
    write_mat("xl_deck_grate", gr_d, gr_n, base_color=(0.56, 0.60, 0.64), metallic=0.30, roughness=0.34, uv_scale=0.80, clear_coat=0.25)
    write_mat("xl_corrugated_hull", ci_d, ci_n, base_color=(0.52, 0.56, 0.60), metallic=0.28, roughness=0.46, uv_scale=0.65)
    write_mat("xl_lab_wall",
              "assets/textures/polyhaven/concrete_wall_004/concrete_wall_004_diff.jpg",
              "assets/textures/polyhaven/concrete_wall_004/concrete_wall_004_nor.jpg",
              base_color=(0.76, 0.82, 0.80), metallic=0.08, roughness=0.50, uv_scale=0.45)
    write_mat("xl_wet_coolant_floor",
              "assets/textures/polyhaven/concrete_floor_worn_001/concrete_floor_worn_001_diff.jpg",
              "assets/textures/polyhaven/concrete_floor_worn_001/concrete_floor_worn_001_nor.jpg",
              base_color=(0.48, 0.54, 0.58), metallic=0.18, roughness=0.14, uv_scale=0.50, clear_coat=0.88)
    write_mat("xl_hazard_yellow", mp_d, mp_n, base_color=(0.92, 0.72, 0.16), metallic=0.22, roughness=0.40, uv_scale=0.80)
    write_mat("xl_blast_door",
              "assets/textures/xenolab/xeno_blast_door.png", mp_n,
              base_color=(1.0, 1.0, 1.0), metallic=0.28, roughness=0.38, uv_scale=1.0, triplanar=0)
    write_mat("xl_xeno_chitin",
              "assets/textures/xenolab/xenomorph_chitin.png", "",
              base_color=(0.96, 1.00, 1.00), metallic=0.22, roughness=0.12, uv_scale=1.0, clear_coat=1.0, triplanar=0)
    write_mat("xl_crt_screen",
              "assets/textures/xenolab/xeno_crt_console.png", "",
              base_color=(1.0, 1.0, 1.0), metallic=0.05, roughness=0.18, uv_scale=1.0, emissive=1.65, triplanar=0)
    write_mat("xl_server_rack",
              "assets/textures/xenolab/xeno_server_leds.png", "",
              base_color=(0.95, 0.95, 0.95), metallic=0.32, roughness=0.32, uv_scale=1.0, emissive=0.55, triplanar=0)
    print("All Xenolab PBR materials ready!")


if __name__ == "__main__":
    main()
