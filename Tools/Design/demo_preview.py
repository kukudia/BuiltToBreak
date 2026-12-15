"""Orthographic preview renders for bundled Building/Base example designs.

Produces a three-panel PNG (top, side, front) using Pillow so layouts can be
reviewed without launching the editor. This is a dev inspection aid only.
"""

from __future__ import annotations

import argparse
import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import demo_design as dd  # noqa: E402

MATERIAL_COLORS = {
    "": (128, 146, 166),
    "metal": (116, 140, 168),
    "stone": (152, 146, 128),
    "wood": (170, 128, 84),
    "glass": (96, 190, 214),
}
CATEGORY_COLORS = {
    "Turret": (236, 72, 64),
    "RepairBotContianer": (250, 170, 60),
    "CollectionBotContainer": (250, 220, 80),
    "PowerGeneratingUnit": (255, 236, 120),
    "PowerTransmissionDevice": (90, 220, 220),
    "CargoHold": (176, 120, 220),
    "CoinHold": (230, 200, 90),
    "TechnologyHold": (130, 200, 255),
    "BaseCore": (255, 255, 255),
    "Rack": (170, 170, 170),
    "Door": (200, 160, 120),
    "Stairs": (190, 190, 150),
}
HANGAR_COLOR = (52, 176, 196)


def color_for(block: dd.Block) -> tuple[int, int, int]:
    if block.part == "Hangar":
        return HANGAR_COLOR
    if block.part in CATEGORY_COLORS:
        return CATEGORY_COLORS[block.part]
    return MATERIAL_COLORS.get(block.material, MATERIAL_COLORS[""])


def render(design: dd.Design, out_path: str, scale: float = 6.0) -> str:
    mins, maxs = design.bounds()
    margin = 6.0
    pad = 28
    dims = (maxs[0] - mins[0] + margin * 2, maxs[1] - mins[1] + margin * 2, maxs[2] - mins[2] + margin * 2)
    top = (int(dims[0] * scale) + pad * 2, int(dims[1] * scale) + pad * 2)   # X horizontal, Y vertical
    side = (int(dims[0] * scale) + pad * 2, int(dims[2] * scale) + pad * 2)  # X horizontal, Z vertical
    front = (int(dims[1] * scale) + pad * 2, int(dims[2] * scale) + pad * 2) # Y horizontal, Z vertical
    gap = 16
    width = max(top[0], side[0] + gap + front[0])
    height = top[1] + gap + max(side[1], front[1])
    img = Image.new("RGB", (width, height), (12, 18, 26))
    draw = ImageDraw.Draw(img, "RGBA")
    try:
        font = ImageFont.truetype("C:/Windows/Fonts/consola.ttf", 13)
    except Exception:
        font = ImageFont.load_default()

    def to_top(p):
        return (pad + (p[0] - (mins[0] - margin)) * scale, pad + (p[1] - (mins[1] - margin)) * scale)

    def to_side(p, ox, oy):
        return (ox + (p[0] - (mins[0] - margin)) * scale, oy + (maxs[2] + margin - p[2]) * scale)

    def to_front(p, ox, oy):
        return (ox + (p[1] - (mins[1] - margin)) * scale, oy + (maxs[2] + margin - p[2]) * scale)

    def footprint(block):
        lo, hi = block.footprint_aabb()
        return lo, hi

    # Sort so big/high blocks draw over small details; hangars translucent last for the top view.
    ordered = sorted(design.blocks, key=lambda b: (b.part == "Hangar", b.pos[2], b.volume()))
    for b in ordered:
        col = color_for(b)
        alpha = 150 if b.part == "Hangar" else (215 if b.volume() >= 8 else 255)
        lo, hi = footprint(b)
        x0, y0 = to_top(lo)
        x1, y1 = to_top(hi)
        if x1 - x0 >= 1.0 and y1 - y0 >= 1.0:
            draw.rectangle([x0, y0, x1, y1], fill=(*col, alpha), outline=(8, 12, 18, 140))
    # Side & front panels: use AABB; draw semitransparent for large blocks.
    ox = 0
    oy = top[1] + gap
    for b in ordered:
        lo, hi = b.aabb()
        col = color_for(b)
        alpha = 140 if b.part == "Hangar" else (200 if b.volume() >= 8 else 240)
        x0, y0 = to_side((lo[0], 0, hi[2]), ox, oy)
        x1, y1 = to_side((hi[0], 0, lo[2]), ox, oy)
        if x1 - x0 >= 0.8 and y1 - y0 >= 0.8:
            draw.rectangle([x0, y0, x1, y1], fill=(*col, alpha))
    ox2 = side[0] + gap
    for b in ordered:
        lo, hi = b.aabb()
        col = color_for(b)
        alpha = 140 if b.part == "Hangar" else (200 if b.volume() >= 8 else 240)
        x0, y0 = to_front((0, lo[1], hi[2]), ox2, oy)
        x1, y1 = to_front((0, hi[1], lo[2]), ox2, oy)
        if x1 - x0 >= 0.8 and y1 - y0 >= 0.8:
            draw.rectangle([x0, y0, x1, y1], fill=(*col, alpha))
    # Labels.
    m = design.metrics()
    legend = (f"{m['name']} | blocks {m['blocks']} | turrets {m['turrets']} repair {m['repair_bots']} "
              f"collect {m['collection_bots']} | gen {m['generators']} relay {m['relays']} | "
              f"height {m['height_m']}m | other_vol {m['other_share_pct']}%")
    draw.text((8, height - 18), legend, fill=(210, 225, 240), font=font)
    draw.text((pad, 4), "TOP (X depth ->, Y width v)", fill=(150, 170, 190), font=font)
    draw.text((pad, oy - 14), "SIDE (X depth ->, Z height ^)", fill=(150, 170, 190), font=font)
    draw.text((ox2, oy - 14), "FRONT (Y width ->, Z height ^)", fill=(150, 170, 190), font=font)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    img.save(out_path)
    return out_path


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("paths", nargs="*")
    ap.add_argument("--out", default=os.path.join(dd.ROOT, "LocalArtifacts", "v4-work", "preview"))
    ap.add_argument("--scale", type=float, default=6.0)
    args = ap.parse_args()
    paths = args.paths
    if not paths:
        for folder in ("Buildings", "Bases"):
            base = os.path.join(dd.ROOT, "Content", "Demo", folder)
            paths += [os.path.join(base, f) for f in sorted(os.listdir(base)) if f.endswith(".json")]
    for path in paths:
        d = dd.design_from_file(path)
        out = os.path.join(args.out, f"{d.name}.png")
        render(d, out, args.scale)
        print(out)
