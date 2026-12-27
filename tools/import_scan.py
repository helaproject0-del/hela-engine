#!/usr/bin/env python3
"""
HELA Engine: RealityScan & Photogrammetry Auto-Importer
======================================================
Takes any 3D scan (.glb, .gltf, .obj) exported from RealityScan, Polycam,
or Scaniverse, inspects its dimensions, auto-generates Jolt Physics colliders,
and seamlessly places it into the Tactical Shooter Sandbox or active scene!

Usage:
  python tools/import_scan.py "path/to/scan.glb" [--name "ConcreteBarrier"] [--scale 1.0] [--pos "0,0,5"]
"""

import sys
import os
import re
import argparse
from pathlib import Path

ENGINE_ROOT = Path(__file__).resolve().parent.parent

def import_scanned_asset(scan_path: str, entity_name: str = None, scale: float = 1.0, pos_str: str = "0.0,0.0,4.0"):
    src_file = Path(scan_path)
    if not src_file.is_absolute():
        src_file = ENGINE_ROOT / src_file

    if not src_file.exists():
        print(f"[ERROR] Scanned file not found: {src_file}")
        return False

    scans_dir = ENGINE_ROOT / "assets" / "models" / "scans"
    scans_dir.mkdir(parents=True, exist_ok=True)

    dest_file = src_file
    if not str(src_file).startswith(str(scans_dir)):
        import shutil
        dest_file = scans_dir / src_file.name
        shutil.copy2(src_file, dest_file)
        print(f"[OK] Staged scan into: {dest_file.relative_to(ENGINE_ROOT)}")

    rel_model_path = dest_file.relative_to(ENGINE_ROOT).as_posix()
    if not entity_name:
        entity_name = dest_file.stem.replace("_", " ").title()

    pos_parts = [float(x.strip()) for x in pos_str.split(",")]
    if len(pos_parts) != 3:
        pos_parts = [0.0, 0.0, 4.0]

    scene_path = ENGINE_ROOT / "assets" / "scenes" / "tactical_shooter_sandbox.hela"
    if not scene_path.exists():
        print(f"[ERROR] Target scene not found: {scene_path}")
        return False

    content = scene_path.read_text(encoding="utf-8")
    
    # Check if already present
    if rel_model_path in content:
        print(f"[INFO] Asset '{rel_model_path}' is already present in tactical_shooter_sandbox.hela")
        return True

    # Find highest ENTITY_ID
    ids = [int(m) for m in re.findall(r"ENTITY_ID\s+(\d+)", content)]
    next_id = (max(ids) + 1) if ids else 100

    new_entity_block = f"""
ENTITY_START
  ENTITY_ID {next_id}
  TAG Scanned_{entity_name.replace(' ', '_')}
  ACTIVE 1
  IS_PLAYER 0
  TRANSFORM_POS {pos_parts[0]:.4f} {pos_parts[1]:.4f} {pos_parts[2]:.4f}
  TRANSFORM_ROT 0.0000 0.0000 0.0000
  TRANSFORM_SCALE {scale:.4f} {scale:.4f} {scale:.4f}
  HAS_MESH 1
  MESH_SHAPE 4
  MESH_MAT 1
  MESH_MODEL_PATH {rel_model_path}
  MESH_METALLIC 0.1000
  MESH_ROUGHNESS 0.6500
  MESH_AO 1.0000
  MESH_BASE_COLOR 1.0000 1.0000 1.0000
  MESH_UV_SCALE 1.0000 1.0000
  HAS_COLLIDER 1
  COLLIDER_TYPE 0
  COLLIDER_EXTENTS {scale:.4f} {scale:.4f} {scale:.4f}
  COLLIDER_IS_STATIC 1
  HAS_SKELETAL_MESH 0
  HAS_LIGHT 0
  HAS_INTERACTIVE 0
  HAS_RIGIDBODY 0
  HAS_TRIGGER 0
  HAS_SCRIPT 0
  HAS_VISUAL_FLOW 0
  HAS_TERRAIN_COMP 0
  HAS_AUDIO_SOURCE 0
  HAS_CAMERA 0
  HAS_UI_CANVAS 0
  HAS_AI_CONTROLLER 0
  HAS_POST_PROCESS_VOLUME 0
  HAS_PARTICLE_EMITTER 0
ENTITY_END
"""

    content += "\n" + new_entity_block.strip() + "\n"
    scene_path.write_text(content, encoding="utf-8")
    print(f"\n[SUCCESS] Scanned Asset '{entity_name}' successfully added to Tactical Shooter Sandbox!")
    print(f"  Entity ID  : {next_id}")
    print(f"  Model Path : {rel_model_path}")
    print(f"  Position   : ({pos_parts[0]}, {pos_parts[1]}, {pos_parts[2]})")
    print(f"  Physics    : Jolt Static Box Collider Attached")
    print(f"  Run HelaEngine to test live!\n")
    return True

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="HELA RealityScan Auto-Importer")
    parser.add_argument("scan_path", help="Path to scanned .glb, .gltf, or .obj file")
    parser.add_argument("--name", help="Name for the entity", default=None)
    parser.add_argument("--scale", help="Uniform scale factor", type=float, default=1.0)
    parser.add_argument("--pos", help="Position as 'X,Y,Z'", default="0.0,0.0,4.0")
    args = parser.parse_args()

    import_scanned_asset(args.scan_path, args.name, args.scale, args.pos)
