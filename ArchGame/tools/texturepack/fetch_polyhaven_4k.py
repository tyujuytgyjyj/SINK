#!/usr/bin/env python3
"""
SINK Engine — Poly Haven 4K CC0 PBR Texture Fetcher & BC7 Packer
Downloads genuine 4K CC0 PBR textures from Poly Haven (api.polyhaven.com),
compresses Ultra (4096x4096, 13 mips) to hardware BC7 via Microsoft texconv.exe,
keeps Low/Medium/High lightweight for integrated GPUs, and builds data/materials/textures.pak.
"""
import argparse
import concurrent.futures
import json
import os
import struct
import subprocess
import sys
import urllib.request
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

REPO = Path(__file__).resolve().parents[2]

UA = "Mozilla/5.0 (compatible; Google-Agent; +https://developers.google.com/crawling/docs/crawlers-fetchers/google-agent)"

MAT_ORDER = [
    "grass", "dry_grass", "dirt", "mud_soil", "gravel", "asphalt",
    "concrete", "rock", "cracked_earth", "forest_floor", "rubble", "paving",
    "brick", "plaster", "wood_planks", "corrugated_metal", "roof_tile", "floor_tile",
]

# 18 SINK materials x 4 unique Poly Haven CC0 4K PBR scans = 72 unique 4K texture sets
POLYHAVEN_MAP = {
    "grass":            ["aerial_grass_rock", "grass_path_2", "grass_path_3", "forrest_ground_01"],
    "dry_grass":        ["dry_ground_01", "dry_ground_rocks", "dry_riverbed_rock", "dry_mud_field_001"],
    "dirt":             ["dirt_floor", "brown_mud_02", "brown_mud_03", "sand_01"],
    "mud_soil":         ["brown_mud_leaves_01", "brown_mud", "brown_mud_dry", "mud_cracked_dry_03"],
    "gravel":           ["gravel_road", "gravel_concrete_03", "pebble_embedded_concrete", "gravelly_sand"],
    "asphalt":          ["asphalt_01", "asphalt_02", "asphalt_03", "aerial_asphalt_01"],
    "concrete":         ["concrete_floor_worn_001", "concrete_floor_02", "concrete_wall_001", "concrete_layers"],
    "rock":             ["rock_face_03", "aerial_rocks_02", "aerial_rocks_04", "rock_boulder_dry"],
    "cracked_earth":    ["cracked_red_ground", "mud_cracked_dry_riverbed_002", "dry_riverbed_rock", "sandstone_cracks"],
    "forest_floor":     ["forest_ground_04", "forest_leaves_02", "forest_leaves_04", "leaves_forest_ground"],
    "rubble":           ["rubble", "broken_brick_wall", "rocks_ground_02", "gravel_stones"],
    "paving":           ["cobblestone_floor_04", "cobblestone_pavement", "large_square_pattern_01", "hexagonal_concrete_paving"],
    "brick":            ["red_brick", "red_brick_03", "brick_4", "cracked_concrete_wall"],
    "plaster":          ["painted_plaster_wall", "white_plaster_02", "beige_wall_001", "plaster_grey_04"],
    "wood_planks":      ["weathered_brown_planks", "brown_planks_03", "wood_floor", "plank_flooring_04"],
    "corrugated_metal": ["corrugated_iron", "corrugated_iron_02", "metal_plate", "rusty_metal_02"],
    "roof_tile":        ["roof_09", "clay_roof_tiles", "ceramic_roof_01", "roof_slates_02"],
    "floor_tile":       ["stone_tiles_02", "laminate_floor_02", "marble_01", "anti_skid_tiles"],
}


# Exact 256-entry SINK voxel palette -> (matIdx, tintMode, flags)
PALETTE_MAP = [
    (-1,0,0),(6,1,1),(6,1,1),(6,1,1),(6,1,1),(6,1,1),(6,1,1),(6,1,1),
    (6,1,1),(6,1,1),(6,1,1),(6,1,1),(6,1,1),(6,1,1),(6,1,1),(6,1,1),
    (6,1,1),(12,1,1),(12,1,1),(12,1,1),(12,1,1),(12,1,1),(12,1,1),(12,1,1),
    (12,1,1),(12,1,1),(12,1,1),(12,1,1),(12,1,1),(13,1,1),(13,1,1),(13,1,1),
    (13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),
    (13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),
    (13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),
    (13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),
    (13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),
    (13,1,1),(13,1,1),(13,1,1),(13,1,1),(13,1,1),(7,0,1),(7,0,1),(7,0,1),
    (7,0,1),(11,1,1),(11,1,1),(11,1,1),(11,1,1),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(15,1,1),(15,1,1),(15,1,1),(15,1,1),(15,1,1),(15,1,1),(15,1,1),
    (15,1,1),(15,1,1),(15,1,1),(15,1,1),(15,1,1),(15,1,1),(15,1,1),(15,1,1),
    (15,1,1),(15,1,1),(14,1,1),(14,1,1),(14,1,1),(14,1,1),(14,1,1),(14,1,1),
    (14,1,1),(14,1,1),(14,1,1),(14,1,1),(16,1,1),(16,1,1),(16,1,1),(16,1,1),
    (16,1,1),(16,1,1),(16,1,1),(16,1,1),(5,1,1),(5,1,1),(4,0,1),(4,0,1),
    (5,1,1),(-1,0,0),(-1,0,0),(17,1,1),(17,1,1),(17,1,1),(17,1,1),(-1,0,0),
    (2,0,1),(2,0,1),(0,0,1),(0,0,1),(0,0,1),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(12,1,1),(12,1,1),(12,1,1),(6,1,1),
    (6,1,1),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
    (-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),(-1,0,0),
]


def load_detail_raws(out_path: Path):
    for det_dir in [
        REPO / "assets_src" / "textures" / "textures" / "detail",
        REPO / "ArchGame" / "assets_src" / "textures" / "textures" / "detail",
    ]:
        if (det_dir / "detail_albedo.png").exists():
            detail_specs = [("detail_albedo.png", 1), ("detail_normal.png", 0), ("detail_mottle.png", 0)]
            detail_raws = []
            for fn, is_srgb in detail_specs:
                im = Image.open(det_dir / fn).convert("RGBA")
                mips = int(np.log2(im.width)) + 1
                detail_raws.append((im.width, mips, is_srgb, mip_chain_rgba8(im, im.width, mips)))
            return detail_raws

    # Fallback: extract existing detail blobs directly from textures.pak (or .bak)
    for cand in [
        out_path.with_suffix(".pak.bak"),
        out_path,
        REPO / "data" / "materials" / "textures.pak",
        REPO / "data" / "textures.pak",
    ]:
        if cand.exists():
            data = cand.read_bytes()
            if data[:4] == b"AGTX":
                det_off = 24 + 18 * 40 + 256 * 4 + 4 * 32
                detail_raws = []
                for i in range(3):
                    px, mips, is_srgb, off, csz, usz, crc = struct.unpack_from("<IIIIIII", data, det_off + i * 28)
                    raw = zlib.decompress(data[off:off + csz])
                    detail_raws.append((px, mips, is_srgb, raw))
                return detail_raws

    # Ultimate fallback: neutral 128px detail maps
    neutral = Image.new("RGBA", (128, 128), (128, 128, 128, 255))
    nraw = mip_chain_rgba8(neutral, 128, 8)
    return [(128, 8, 1, nraw), (128, 8, 0, nraw), (128, 8, 0, nraw)]

TEXCONV_URL = "https://github.com/microsoft/DirectXTex/releases/latest/download/texconv.exe"


def http_get_json(url: str) -> dict:
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=25) as r:
        return json.loads(r.read().decode("utf-8"))


def download_file(url: str, dst: Path):
    if dst.exists() and dst.stat().st_size > 1024:
        return
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_suffix(dst.suffix + ".part")
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=60) as r, open(tmp, "wb") as f:
        while True:
            chunk = r.read(1024 * 256)
            if not chunk:
                break
            f.write(chunk)
    tmp.replace(dst)


def ensure_texconv(tool_dir: Path) -> Path:
    tc = tool_dir / "texconv.exe"
    if not tc.exists():
        print(f"[texconv] Downloading official Microsoft DirectXTex texconv.exe ...")
        download_file(TEXCONV_URL, tc)
    return tc


def read_dds_payload(dds_path: Path) -> bytes:
    """Extracts raw mipmap payload bytes from a DDS (DX10 BC7) file."""
    data = dds_path.read_bytes()
    if data[:4] != b"DDS ":
        raise RuntimeError(f"Invalid DDS header: {dds_path}")
    # DDS_HEADER is 124 bytes after 4-byte magic; check pixelFormat FourCC at offset 84
    fourcc = data[84:88]
    offset = 128
    if fourcc == b"DX10":
        offset += 20  # DDS_HEADER_DXT10
    return data[offset:]


def srgb_to_linear(u8: np.ndarray) -> np.ndarray:
    x = u8.astype(np.float32) / 255.0
    return np.where(x <= 0.04045, x / 12.92, np.power((x + 0.055) / 1.055, 2.4))


def mip_chain_rgba8(img_rgba: Image.Image, target_px: int, mip_count: int) -> bytes:
    im = img_rgba.resize((target_px, target_px), Image.Resampling.LANCZOS)
    chunks = []
    cur = im
    s = target_px
    for m in range(mip_count):
        if m > 0:
            s = max(1, s // 2)
            cur = cur.resize((s, s), Image.Resampling.LANCZOS)
        chunks.append(cur.tobytes("raw", "RGBA"))
    return b"".join(chunks)


def fetch_slug_maps(slug: str, cache_dir: Path, res: str = "4k") -> dict:
    sdir = cache_dir / slug
    sdir.mkdir(parents=True, exist_ok=True)
    meta_file = sdir / "files.json"
    if meta_file.exists():
        files = json.loads(meta_file.read_text(encoding="utf-8"))
    else:
        files = http_get_json(f"https://api.polyhaven.com/files/{slug}")
        meta_file.write_text(json.dumps(files), encoding="utf-8")

    want = {
        "diff": ("Diffuse", ["jpg", "png"]),
        "nor":  ("nor_dx",  ["png", "jpg"]),
        "rough":("Rough",   ["jpg", "png"]),
        "ao":   ("AO",      ["jpg", "png"]),
        "disp": ("Displacement", ["jpg", "png"]),
    }
    paths = {}
    for key, (ph_key, fmts) in want.items():
        if ph_key not in files:
            continue
        res_dict = files[ph_key].get(res) or files[ph_key].get("2k") or files[ph_key].get("1k")
        if not res_dict:
            continue
        for fmt in fmts:
            if fmt in res_dict:
                url = res_dict[fmt]["url"]
                ext = ".png" if fmt == "png" else ".jpg"
                out_p = sdir / f"{slug}_{key}_{res}{ext}"
                download_file(url, out_p)
                paths[key] = out_p
                break
    return paths


def build_slice_images(paths: dict, size_px: int):
    diff = Image.open(paths["diff"]).convert("RGB").resize((size_px, size_px), Image.Resampling.LANCZOS)
    if "rough" in paths:
        rough = Image.open(paths["rough"]).convert("L").resize((size_px, size_px), Image.Resampling.LANCZOS)
    else:
        rough = Image.new("L", (size_px, size_px), 204)

    r, g, b = diff.split()
    map0 = Image.merge("RGBA", (r, g, b, rough))

    if "nor" in paths:
        nor = Image.open(paths["nor"]).convert("RGB").resize((size_px, size_px), Image.Resampling.LANCZOS)
        nr, ng, _ = nor.split()
    else:
        nr = Image.new("L", (size_px, size_px), 128)
        ng = Image.new("L", (size_px, size_px), 128)

    ao = Image.open(paths["ao"]).convert("L").resize((size_px, size_px), Image.Resampling.LANCZOS) if "ao" in paths else Image.new("L", (size_px, size_px), 255)
    disp = Image.open(paths["disp"]).convert("L").resize((size_px, size_px), Image.Resampling.LANCZOS) if "disp" in paths else Image.new("L", (size_px, size_px), 128)
    map1 = Image.merge("RGBA", (nr, ng, ao, disp))
    return map0, map1


def compress_bc7_texconv(texconv: Path, png_path: Path, srgb: bool, work_dir: Path) -> bytes:
    fmt = "BC7_UNORM_SRGB" if srgb else "BC7_UNORM"
    cmd = [
        str(texconv),
        "-f", fmt,
        "-m", "0",          # full mipmap chain (13 mips for 4096)
        "-sepalpha",
        "-y",
        "-nologo",
        "-o", str(work_dir),
        str(png_path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"texconv failed for {png_path}: {res.stderr or res.stdout}")
    dds_path = work_dir / (png_path.stem + ".dds")
    payload = read_dds_payload(dds_path)
    dds_path.unlink(missing_ok=True)
    return payload


def main():
    ap = argparse.ArgumentParser(description="Fetch Poly Haven 4K CC0 PBR textures and pack AGTX BC7 textures.pak")
    ap.add_argument("--res", default="4k", choices=["1k", "2k", "4k"], help="Poly Haven resolution (default 4k)")
    ap.add_argument("--out", default=str(REPO / "data" / "materials" / "textures.pak"))
    ap.add_argument("--cache", default=str(REPO / "assets_src" / "polyhaven_cache"))
    ap.add_argument("--workers", type=int, default=6)
    args = ap.parse_args()

    res_px = {"1k": 1024, "2k": 2048, "4k": 4096}[args.res]
    ultra_mips = int(np.log2(res_px)) + 1

    cache_dir = Path(args.cache)
    work_dir = cache_dir / "_bc7_tmp"
    work_dir.mkdir(parents=True, exist_ok=True)
    texconv = ensure_texconv(Path(__file__).resolve().parent)

    # 1. Deduplicate slugs and download in parallel
    all_slugs = sorted({sl for slugs in POLYHAVEN_MAP.values() for sl in slugs})
    print(f"[1/4] Fetching {len(all_slugs)} unique Poly Haven {args.res.upper()} CC0 PBR sets...")
    slug_paths = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as ex:
        futs = {ex.submit(fetch_slug_maps, sl, cache_dir, args.res): sl for sl in all_slugs}
        done = 0
        for fut in concurrent.futures.as_completed(futs):
            sl = futs[fut]
            slug_paths[sl] = fut.result()
            done += 1
            print(f"  [{done:2d}/{len(all_slugs)}] {sl}")

    # 2. Build 72 slices (Low 16px, Med 32px, High 64px RGBA8 + Ultra 4096px BC7!)
    print(f"[2/4] Compressing 72 slices to {res_px}x{res_px} BC7 ({ultra_mips} mips)...")
    low_m0, med_m0, high_m0, high_m1 = [], [], [], []
    ultra_m0_bc7, ultra_m1_bc7 = [], []
    mat_infos = []

    for mi, mat_name in enumerate(MAT_ORDER):
        slugs = POLYHAVEN_MAP[mat_name]
        mean_acc = np.zeros(3, dtype=np.float64)
        for vi, sl in enumerate(slugs):
            m0, m1 = build_slice_images(slug_paths[sl], res_px)
            arr0 = np.asarray(m0, dtype=np.uint8)
            mean_acc += srgb_to_linear(arr0[:, :, :3]).mean(axis=(0, 1))

            low_m0.append(mip_chain_rgba8(m0, 16, 5))
            med_m0.append(mip_chain_rgba8(m0, 32, 6))
            high_m0.append(mip_chain_rgba8(m0, 64, 7))
            high_m1.append(mip_chain_rgba8(m1, 64, 7))

            p0 = work_dir / f"s_{mi}_{vi}_m0.png"
            p1 = work_dir / f"s_{mi}_{vi}_m1.png"
            m0.save(p0)
            m1.save(p1)
            ultra_m0_bc7.append(compress_bc7_texconv(texconv, p0, True, work_dir))
            ultra_m1_bc7.append(compress_bc7_texconv(texconv, p1, False, work_dir))
            p0.unlink(missing_ok=True)
            p1.unlink(missing_ok=True)
            print(f"  Encoded {mat_name}[{vi}] ({sl}) -> {res_px}px BC7")

        mean_acc /= len(slugs)
        name_b = mat_name.encode("ascii")[:15].ljust(16, b"\x00")
        cat = 0 if mat_name in ("grass", "dry_grass", "dirt", "mud_soil", "gravel", "asphalt", "rock", "cracked_earth", "forest_floor", "rubble", "paving") else 1
        mat_infos.append(struct.pack("<16sfffffBBH", name_b, float(mean_acc[0]), float(mean_acc[1]), float(mean_acc[2]), 0.80, 2.0, 1, cat, 0))

    # 3. Palette map (exact 138/256 SINK palette mapping)
    pal_entries = [struct.pack("<hBB", m, t, fl) for (m, t, fl) in PALETTE_MAP]

    # 4. Pack detail maps + compress tiers into AGTX v1
    print("[3/4] Compressing tiers and writing AGTX textures.pak...")
    tier_raws = [
        (16, 5, 0, b"".join(low_m0)),     # low: RGBA8, no normal
        (32, 6, 0, b"".join(med_m0)),     # medium: RGBA8, no normal
        (64, 7, 1, b"".join(high_m0) + b"".join(high_m1)), # high: RGBA8 + normal
        (res_px, ultra_mips, 3, b"".join(ultra_m0_bc7) + b"".join(ultra_m1_bc7)), # ultra: BC7 (bit1=2) + normal (bit0=1)
    ]

    out_path = Path(args.out)
    if out_path.exists() and not out_path.with_suffix(".pak.bak").exists():
        out_path.with_suffix(".pak.bak").write_bytes(out_path.read_bytes())
    detail_raws = load_detail_raws(out_path)

    # Compress all blobs
    header_size = 24
    table_size = 18 * 40 + 256 * 4 + 4 * 32 + 3 * 28
    cur_off = header_size + table_size

    tier_tocs = []
    tier_comps = []
    for px, mips, nrm_flags, raw in tier_raws:
        comp = zlib.compress(raw, level=6)
        crc = zlib.crc32(raw) & 0xFFFFFFFF
        tier_tocs.append(struct.pack("<IIIIIIII", px, mips, 72, nrm_flags, cur_off, len(comp), len(raw), crc))
        tier_comps.append(comp)
        cur_off += len(comp)

    det_tocs = []
    det_comps = []
    for px, mips, is_srgb, raw in detail_raws:
        comp = zlib.compress(raw, level=6)
        crc = zlib.crc32(raw) & 0xFFFFFFFF
        det_tocs.append(struct.pack("<IIIIIII", px, mips, is_srgb, cur_off, len(comp), len(raw), crc))
        det_comps.append(comp)
        cur_off += len(comp)

    table_bytes = b"".join(mat_infos) + b"".join(pal_entries) + b"".join(tier_tocs) + b"".join(det_tocs)
    table_crc = zlib.crc32(table_bytes) & 0xFFFFFFFF
    hdr = struct.pack("<4sIIIII", b"AGTX", 1, 18, 4, 3, table_crc)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(hdr)
        f.write(table_bytes)
        for c in tier_comps:
            f.write(c)
        for c in det_comps:
            f.write(c)

    print(f"[4/4] Done! Wrote {out_path} ({out_path.stat().st_size / (1024*1024):.1f} MB)")


if __name__ == "__main__":
    main()
