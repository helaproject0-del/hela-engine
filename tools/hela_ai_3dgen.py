#!/usr/bin/env python3
"""
HELA Engine AI 3D Asset & Gaussian Splatting Generator Bridge
=============================================================
Supports:
  1. hunyuan3d  : Direct Text-to-3D or Image-to-3D -> Full Textured PBR .glb (tencent/Hunyuan3D-2)
  2. trellis    : Image-to-3D (or Text -> Reference Image -> 3D) -> Textured .glb + Native 3DGS .ply (trellis-community/TRELLIS)
  3. hunyuan_fast: Fast shape-only .glb generation fallback (tencent/Hunyuan3D-2 /shape_generation)

Stdout protocol (parsed by HELA Studio EditorAI3DGenerator):
  STATUS:<progress 0..100>:<message>
  DONE_GLB:<relative_or_abs_path_to_glb>
  DONE_PLY:<relative_or_abs_path_to_ply>
  ERROR:<message>
"""

import argparse
import inspect
import os
import re
import shutil
import sys
import tempfile
import time
import urllib.parse
import urllib.request


def make_gradio_client(space: str, hf_token: str | None):
    from gradio_client import Client

    kwargs = {"verbose": False}
    if hf_token:
        params = inspect.signature(Client.__init__).parameters
        if "token" in params:
            kwargs["token"] = hf_token
        elif "hf_token" in params:
            kwargs["hf_token"] = hf_token
    return Client(space, **kwargs)


def emit(tag: str, msg: str) -> None:
    print(f"{tag}:{msg}", flush=True)


def sanitize_name(text: str) -> str:
    cleaned = re.sub(r"[^a-zA-Z0-9_-]+", "_", text.strip().lower()).strip("_")
    if not cleaned:
        cleaned = "ai_asset"
    return cleaned[:40]


def extract_filepath(val) -> str:
    if isinstance(val, str):
        return val
    if isinstance(val, dict):
        for k in ("value", "path", "name", "url"):
            if k in val and isinstance(val[k], str) and val[k]:
                return val[k]
    return ""


def save_preview_thumbnail(src_image: str, out_preview_path: str) -> str:
    """Saves a crisp 256x256 PNG thumbnail alongside the generated 3D asset."""
    if not src_image or not os.path.isfile(src_image):
        return ""
    try:
        from PIL import Image

        with Image.open(src_image) as im:
            im = im.convert("RGBA")
            im.thumbnail((256, 256), Image.Resampling.LANCZOS)
            canvas = Image.new("RGBA", (256, 256), (22, 26, 36, 255))
            ox = (256 - im.width) // 2
            oy = (256 - im.height) // 2
            canvas.paste(im, (ox, oy), im)
            canvas.save(out_preview_path, format="PNG")
            return out_preview_path
    except Exception:
        try:
            shutil.copy2(src_image, out_preview_path)
            return out_preview_path
        except Exception:
            return ""


def generate_reference_image_from_text(prompt: str, hf_token: str | None, out_path: str) -> str:
    """Generates a clean studio-lit reference image on neutral background for Image-to-3D (TRELLIS)."""
    emit("STATUS", "15:Generating clean 3D-ready studio concept image from prompt...")
    styled_prompt = (
        f"{prompt}, single isolated 3D game asset centered on plain solid neutral white studio background, "
        f"sharp PBR materials, crisp details, orthographic 3/4 view, no text, no watermark"
    )

    # Attempt 1: Hugging Face FLUX.1-schnell Space (fast, clean studio renders)
    try:
        client = make_gradio_client("black-forest-labs/FLUX.1-schnell", hf_token)
        res = client.predict(
            prompt=styled_prompt,
            seed=0,
            randomize_seed=True,
            width=768,
            height=768,
            num_inference_steps=4,
            api_name="/infer",
        )
        img_file = extract_filepath(res[0] if isinstance(res, (list, tuple)) else res)
        if img_file and os.path.isfile(img_file):
            shutil.copy2(img_file, out_path)
            return out_path
    except Exception as e:
        emit("STATUS", f"18:FLUX Space busy ({str(e)[:80]}), trying Pollinations image fallback...")

    # Attempt 2: Pollinations.ai free HTTP image endpoint
    try:
        encoded = urllib.parse.quote(styled_prompt)
        url = f"https://image.pollinations.ai/prompt/{encoded}?width=768&height=768&nologo=true&seed={int(time.time()) % 100000}"
        req = urllib.request.Request(url, headers={"User-Agent": "HELA-Engine-AI3DGen/1.0"})
        with urllib.request.urlopen(req, timeout=45) as resp:
            data = resp.read()
            if len(data) > 4096:
                with open(out_path, "wb") as f:
                    f.write(data)
                return out_path
    except Exception as e:
        raise RuntimeError(f"Could not synthesize reference image from text prompt: {e}")

    raise RuntimeError("Reference image generation returned empty payload.")


def run_hunyuan3d(prompt: str, image_path: str, out_dir: str, stem: str, hf_token: str | None, textured: bool = True) -> tuple[str, str, str]:
    from gradio_client import handle_file

    tmp_img = ""
    if not image_path or not os.path.isfile(image_path):
        if not prompt:
            raise RuntimeError("Hunyuan3D-2 requires either a text prompt or an input reference image.")
        tmp_img = os.path.join(tempfile.gettempdir(), f"hela_hunyuan_ref_{int(time.time())}.png")
        image_path = generate_reference_image_from_text(prompt, hf_token, tmp_img)

    try:
        emit("STATUS", "25:Connecting to Tencent Hunyuan3D-2 Cloud GPU (NVIDIA A10G)...")
        client = make_gradio_client("tencent/Hunyuan3D-2", hf_token)

        img_input = handle_file(image_path)
        caption_input = None
        preview_out = os.path.join(out_dir, f"{stem}_preview.png")

        if textured:
            emit("STATUS", "45:Synthesizing 3D mesh + PBR textures on Cloud GPU (25-60s)...")
            try:
                res = client.predict(
                    caption=caption_input,
                    image=img_input,
                    mv_image_front=None,
                    mv_image_back=None,
                    mv_image_left=None,
                    mv_image_right=None,
                    steps=25,
                    guidance_scale=5.0,
                    seed=1234,
                    octree_resolution=256,
                    check_box_rembg=True,
                    num_chunks=8000,
                    randomize_seed=True,
                    api_name="/generation_all",
                )
                # res = (white_mesh_file, textured_mesh_file, html, stats, seed)
                textured_src = extract_filepath(res[1]) if len(res) > 1 else ""
                white_src = extract_filepath(res[0]) if len(res) > 0 else ""
                chosen = textured_src if (textured_src and os.path.isfile(textured_src)) else white_src
                if chosen and os.path.isfile(chosen):
                    out_glb = os.path.join(out_dir, f"{stem}.glb")
                    shutil.copy2(chosen, out_glb)
                    saved_preview = save_preview_thumbnail(image_path, preview_out)
                    return out_glb, "", saved_preview
            except Exception as e:
                emit("STATUS", f"55:Full textured pass busy ({str(e)[:90]}), falling back to fast shape pass...")

        emit("STATUS", "60:Running fast Hunyuan3D-2 geometry pass...")
        res = client.predict(
            caption=caption_input,
            image=img_input,
            mv_image_front=None,
            mv_image_back=None,
            mv_image_left=None,
            mv_image_right=None,
            steps=20,
            guidance_scale=5.0,
            seed=1234,
            octree_resolution=256,
            check_box_rembg=True,
            num_chunks=8000,
            randomize_seed=True,
            api_name="/shape_generation",
        )
        src = extract_filepath(res[0]) if len(res) > 0 else ""
        if not src or not os.path.isfile(src):
            raise RuntimeError("Hunyuan3D-2 did not return a valid .glb file.")
        out_glb = os.path.join(out_dir, f"{stem}.glb")
        shutil.copy2(src, out_glb)
        saved_preview = save_preview_thumbnail(image_path, preview_out)
        return out_glb, "", saved_preview
    finally:
        if tmp_img and os.path.isfile(tmp_img):
            try:
                os.remove(tmp_img)
            except OSError:
                pass


def run_trellis(prompt: str, image_path: str, out_dir: str, stem: str, hf_token: str | None, want_gaussian: bool = True) -> tuple[str, str, str]:
    from gradio_client import handle_file

    tmp_img = ""
    if not image_path or not os.path.isfile(image_path):
        if not prompt:
            raise RuntimeError("TRELLIS requires either a text prompt or an input reference image.")
        tmp_img = os.path.join(tempfile.gettempdir(), f"hela_trellis_ref_{int(time.time())}.png")
        image_path = generate_reference_image_from_text(prompt, hf_token, tmp_img)

    try:
        emit("STATUS", "25:Connecting to TRELLIS 3DGS + PBR Cloud GPU (NVIDIA A10G)...")
        client = make_gradio_client("trellis-community/TRELLIS", hf_token)
        client.predict(api_name="/start_session")

        emit("STATUS", "35:Preprocessing subject silhouette & removing background...")
        prep_img = client.predict(image=handle_file(image_path), api_name="/preprocess_image")
        prep_path = extract_filepath(prep_img)
        use_img = handle_file(prep_path) if (prep_path and os.path.isfile(prep_path)) else handle_file(image_path)

        emit("STATUS", "55:Generating 3D Latent Representation + PBR .glb Mesh on Cloud GPU...")
        res = client.predict(
            image=use_img,
            multiimages=[],
            seed=0,
            ss_guidance_strength=7.5,
            ss_sampling_steps=12,
            slat_guidance_strength=3.0,
            slat_sampling_steps=12,
            multiimage_algo="stochastic",
            mesh_simplify=0.95,
            texture_size=1024,
            api_name="/generate_and_extract_glb",
        )
        out_glb = ""
        glb_src = extract_filepath(res[2]) if len(res) > 2 else (extract_filepath(res[1]) if len(res) > 1 else "")
        if glb_src and os.path.isfile(glb_src):
            out_glb = os.path.join(out_dir, f"{stem}.glb")
            shutil.copy2(glb_src, out_glb)

        out_ply = ""
        if want_gaussian:
            emit("STATUS", "80:Extracting Native 3D Gaussian Splatting (.ply) from TRELLIS...")
            try:
                gs_res = client.predict(api_name="/extract_gaussian")
                ply_src = extract_filepath(gs_res[1]) if len(gs_res) > 1 else (extract_filepath(gs_res[0]) if len(gs_res) > 0 else "")
                if ply_src and os.path.isfile(ply_src):
                    out_ply = os.path.join(out_dir, f"{stem}.ply")
                    shutil.copy2(ply_src, out_ply)
            except Exception as e:
                emit("STATUS", f"85:Gaussian PLY extraction skipped ({str(e)[:80]}), PBR GLB ready!")

        if not out_glb and not out_ply:
            raise RuntimeError("TRELLIS did not return a valid .glb or .ply artifact.")

        preview_src = prep_path if (prep_path and os.path.isfile(prep_path)) else image_path
        saved_preview = save_preview_thumbnail(preview_src, os.path.join(out_dir, f"{stem}_preview.png"))
        return out_glb, out_ply, saved_preview
    finally:
        if tmp_img and os.path.isfile(tmp_img):
            try:
                os.remove(tmp_img)
            except OSError:
                pass


def main() -> int:
    parser = argparse.ArgumentParser(description="HELA Engine AI 3D Mesh + 3DGS Generator")
    parser.add_argument("--backend", choices=["hunyuan3d", "trellis", "hunyuan_fast"], default="hunyuan3d")
    parser.add_argument("--prompt", default="", help="Text prompt describing the 3D asset or landmark")
    parser.add_argument("--image", default="", help="Optional path to local reference image")
    parser.add_argument("--out-dir", default="assets/models/ai_generated", help="Output directory")
    parser.add_argument("--name", default="", help="Optional output file stem")
    parser.add_argument("--hf-token", default="", help="Optional Hugging Face API token for priority ZeroGPU quota")
    parser.add_argument("--no-gaussian", action="store_true", help="Skip .ply extraction in TRELLIS mode")
    args = parser.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    hf_token = args.hf_token.strip() or os.environ.get("HF_TOKEN", "").strip() or None

    base_name = args.name.strip() or sanitize_name(args.prompt or os.path.splitext(os.path.basename(args.image))[0] or "hela_asset")
    stem = f"{base_name}_{int(time.time()) % 100000}"

    try:
        emit("STATUS", "5:Starting HELA AI 3D Cloud Pipeline...")
        if args.backend == "trellis":
            glb_path, ply_path, preview_path = run_trellis(args.prompt, args.image, args.out_dir, stem, hf_token, not args.no_gaussian)
        elif args.backend == "hunyuan_fast":
            glb_path, ply_path, preview_path = run_hunyuan3d(args.prompt, args.image, args.out_dir, stem, hf_token, textured=False)
        else:
            glb_path, ply_path, preview_path = run_hunyuan3d(args.prompt, args.image, args.out_dir, stem, hf_token, textured=True)

        emit("STATUS", "100:AI 3D Asset Generation Complete!")
        if glb_path:
            emit("DONE_GLB", glb_path.replace("\\", "/"))
        if ply_path:
            emit("DONE_PLY", ply_path.replace("\\", "/"))
        if preview_path:
            emit("DONE_PREVIEW", preview_path.replace("\\", "/"))
        return 0
    except Exception as e:
        emit("ERROR", str(e).replace("\n", " "))
        return 1


if __name__ == "__main__":
    sys.exit(main())
