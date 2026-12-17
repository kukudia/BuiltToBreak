"""Shared authoring toolkit for BuiltToBreak bundled Building/Base example designs.

Design coordinates follow the UE design grid in metres:
  X = depth, Y = width, Z = height (up).
The JSON on disk stores (posX, posY, posZ) = (UE Y, UE Z, UE X) and the grid
footprint as (x, y, z) = (UE Y, UE Z, UE X); rotations are reordered to move
the UE quaternion into (rotX, rotY, rotZ, rotW). This module hides that mapping
so layouts are authored in one consistent coordinate system.

The power-network replica mirrors BTBRuntime/Private/Power/PowerNetwork.cpp so
`Design.validate()` predicts the BTB.Editor.DemoServices result before opening
the editor: generators feed relays inside a +/-10 m box per axis, relays link to
relays inside +/-10 m per axis, and a load is covered by any relay of a powered
component inside the relay's +/-5 m box per axis. Every load must run at full
efficiency.
"""

from __future__ import annotations

import copy
import json
import math
import os
import struct
from dataclasses import dataclass, field
from typing import Iterable, Sequence

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# ---------------------------------------------------------------------------
# Catalog snapshot (from Content/BTB/Data/Parts/Definitions via UE Python dump)
# ---------------------------------------------------------------------------

@dataclass(frozen=True)
class Part:
    key: str
    part_id: str
    legacy: str
    dims: tuple[float, float, float]  # UE X (depth), Y (width), Z (height) in grid cells (metres)
    power: str = "none"  # none | generator | relay | load
    output: float = 0.0
    power_range: float = 0.0
    connection_range: float = 0.0
    min_work: float = 0.0
    standard_work: float = 0.0
    turret: bool = False
    hangar: bool = False
    supports_material: bool = False


def _p(key, part_id, legacy, dims, **kw):
    return Part(key, part_id, legacy, dims, **kw)


PARTS: dict[str, Part] = {p.key: p for p in [
    _p("1x1x1", "330999dca4fa22a48b04ae70b152aee1", "Blocks/1x1x1", (1, 1, 1), supports_material=True),
    _p("2x1x1", "c473fbae9f156cc40a67441afa0e8d0c", "Blocks/2x1x1", (1, 2, 1), supports_material=True),
    _p("2x2x1", "8adb48362f432f445899a8b2d69440bb", "Blocks/2x2x1", (1, 2, 2), supports_material=True),
    _p("2x2x2", "4e7a5552c274afa448f3b818472b788c", "Blocks/2x2x2", (2, 2, 2), supports_material=True),
    _p("Armor12x6x2", "07aaa41de6235304296f0222c9415f99", "Blocks/CombatStructures/Armor12x6x2", (2, 12, 6)),
    _p("Armor2x6x16", "31d2d9f7f1bb4f848bad5be5c38a8025", "Blocks/CombatStructures/Armor2x6x16", (16, 2, 6)),
    _p("BaseCore", "btb.base-core", "", (1, 1, 1)),
    _p("CargoHold", "58afb0241e52da849970fc43b3be86cb", "Blocks/CargoHold", (2, 2, 2), power="load", min_work=10, standard_work=20),
    _p("Cockpit", "875b5c34d96955f46acd8cf88e0d4eeb", "Blocks/Cockpit", (1, 1, 1)),
    _p("CoinHold", "59951d3b805e77e4a840c70e678cecea", "Blocks/CoinHold", (1, 1, 1), power="load", min_work=10, standard_work=20),
    _p("CollectionBotContainer", "25c33151964852a4c837a4e28adfbebc", "Blocks/CollectionBotContainer", (1, 1, 1), power="load", min_work=20, standard_work=20),
    _p("Door", "ef263eb92a97e9b45abe1e7bc98b3d80", "Blocks/Door", (1, 1, 1)),
    _p("Hangar", "72308182e6adf6946bac9b7fa5fb861f", "Hangars/Hangar", (1, 1, 1), hangar=True),
    _p("PowerGeneratingUnit", "45c0a8b70539ec64585401dfecbe1a37", "Blocks/PowerGeneratingUnit", (2, 2, 2), power="generator", output=4000),
    _p("PowerTransmissionDevice", "3080f7665f22eb74684e4f669efea82b", "Blocks/PowerTransmissionDevice", (1, 1, 1), power="relay", power_range=500, connection_range=1000),
    _p("RepairBotContianer", "8874a998f663cb5489cc7df61a95430e", "Blocks/RepairBotContianer", (1, 1, 1), power="load", min_work=100, standard_work=100),
    _p("TechnologyHold", "3f19ab9bc623c97439beb755aa71a2d8", "Blocks/TechnologyHold", (1, 1, 1), power="load", min_work=10, standard_work=20),
    _p("Turret", "a761d4bb42374e79aaf1df0d66f19e42", "Blocks/Turret", (1, 1, 1), power="load", min_work=150, standard_work=300, turret=True),
    _p("Rack", "9772707fb16cc5645b5400e91bb6e138", "Blocks/Rack", (1, 1, 1)),
    _p("Stairs", "7af3f54da9c5d374b9b08227463f50ba", "Blocks/Stairs", (1, 1, 1)),
    _p("Structure_10x1x8", "0df4424c458b02d4ea927428cc572582", "WorldBlueprints/Parts/Structure_10x1x8", (8, 10, 1)),
    _p("Structure_12x1x10", "298fe66e787ac204cb683a67404f56b5", "WorldBlueprints/Parts/Structure_12x1x10", (10, 12, 1)),
    _p("Structure_1x3x8", "0c2d8b84dc4806f4babb99fac4ecdd96", "WorldBlueprints/Parts/Structure_1x3x8", (8, 1, 3)),
    _p("Structure_1x4x9", "01021170d9d37be439632324933eff8e", "WorldBlueprints/Parts/Structure_1x4x9", (9, 1, 4)),
    _p("Structure_2x3x5", "e4e4b29850b268a45bd409a607d87438", "WorldBlueprints/Parts/Structure_2x3x5", (5, 2, 3)),
    _p("Structure_2x8x2", "4376add89b2f1e840a53b7db43af9b1a", "WorldBlueprints/Parts/Structure_2x8x2", (2, 2, 8)),
    _p("Structure_4x1x2", "985f7e8e1b913ae4392b095abf64ea8d", "WorldBlueprints/Parts/Structure_4x1x2", (2, 4, 1)),
    _p("Structure_8x1x8", "5d0fd7feed81a414d98e722bcaf3fac9", "WorldBlueprints/Parts/Structure_8x1x8", (8, 8, 1)),
    _p("Structure_8x3x1", "5e545abcb1e6d424298c6d9cf750addc", "WorldBlueprints/Parts/Structure_8x3x1", (1, 8, 3)),
]}

LEGACY_TO_KEY = {p.legacy: p.key for p in PARTS.values() if p.legacy}
# Buildings use legacy short paths like "Blocks/Turret"; bases store part GUIDs.
SHORT_TO_KEY = {p.legacy.replace("Assets/Resources/", ""): p.key for p in PARTS.values() if p.legacy}

MATERIALS = {"metal", "wood", "stone", "glass"}

# ---------------------------------------------------------------------------
# V5: all example blocks are built from the 1-2 m definition set
# ---------------------------------------------------------------------------
#
# The approved V4 silhouettes used the large Armor*/Structure_* definition
# parts (sides 4-16 m).  Examples must now use only parts whose every side is
# below 3 m: the standard 1x1x1 / 2x1x1 / 2x2x1 / 2x2x2 definition blocks.
# `Design.add` transparently tiles a large canonical part with those bricks in
# the same rotated footprint, so the generated geometry, power network,
# turret layout, clearances and foundation stay identical while every module
# in the JSON is a small definition part.  Hangars keep their authored size
# (they are the functional DA_Part_Hangar instances).

# (extent x, extent y, extent z) in the *parent local* axes -> (part key, brick yaw)
SMALL_BRICK_BY_EXTENT = {
    (2, 2, 2): ("2x2x2", 0),
    (2, 1, 2): ("2x2x1", 90),
    (1, 2, 2): ("2x2x1", 0),
    (2, 1, 1): ("2x1x1", 90),
    (1, 2, 1): ("2x1x1", 0),
    (1, 1, 1): ("1x1x1", 0),
}

_LAYER_FOOTPRINTS = {
    2: ((2, 2), (2, 1), (1, 2), (1, 1)),
    1: ((2, 1), (1, 2), (1, 1)),
}

_LAYER_COVER_CACHE: dict[tuple[int, int, int], tuple[tuple[int, int, int, int], ...]] = {}


def _cover_rect(dx: int, dy: int, thickness: int) -> tuple[tuple[int, int, int, int], ...]:
    """Exact tile of a dx*dy rectangle with the allowed brick footprint for a layer."""
    key = (dx, dy, thickness)
    cached = _LAYER_COVER_CACHE.get(key)
    if cached is not None:
        return cached
    footprints = _LAYER_FOOTPRINTS[thickness]
    cells = dx * dy
    full = (1 << cells) - 1
    result: list[tuple[int, int, int, int]] = []

    def solve(mask: int) -> bool:
        if mask == full:
            return True
        free = full & ~mask
        index = (free & -free).bit_length() - 1
        cx, cy = index % dx, index // dx
        for ex, ey in footprints:
            if cx + ex > dx or cy + ey > dy:
                continue
            bits = 0
            for yy in range(cy, cy + ey):
                row = ((1 << ex) - 1) << (yy * dx + cx)
                if mask & row:
                    bits = -1
                    break
                bits |= row
            if bits < 0:
                continue
            result.append((cx, cy, ex, ey))
            if solve(mask | bits):
                return True
            result.pop()
        return False

    if not solve(0):
        raise ValueError(f"no {thickness} m brick tiling for {dx}x{dy} rectangle")
    out = tuple(result)
    _LAYER_COVER_CACHE[key] = out
    return out


_TILE_CACHE: dict[tuple[int, int, int], tuple[tuple[str, int, tuple[float, float, float]], ...]] = {}


def tile_large_part(dims: Sequence[float]) -> tuple[tuple[str, int, tuple[float, float, float]], ...]:
    """Return (part key, brick yaw, parent-local centre) bricks filling a large part box."""
    if any(abs(v - round(v)) > 1e-6 for v in dims):
        raise ValueError(f"large part needs integer grid dimensions, got {dims}")
    dx, dy, dz = (int(round(v)) for v in dims)
    key = (dx, dy, dz)
    cached = _TILE_CACHE.get(key)
    if cached is not None:
        return cached
    bricks: list[tuple[str, int, tuple[float, float, float]]] = []
    z = 0
    while z < dz:
        thickness = 2 if dz - z >= 2 else 1
        for cx, cy, ex, ey in _cover_rect(dx, dy, thickness):
            extent = (ex, ey, thickness)
            if extent == (1, 1, 2):
                # No 1x1x2 brick exists in the definition set; use two stacked 1x1x1.
                for k in range(2):
                    bricks.append(("1x1x1", 0, (cx + 0.5 - dx / 2.0, cy + 0.5 - dy / 2.0,
                                                 z + k + 0.5 - dz / 2.0)))
                continue
            if extent == (1, 1, 1):
                bricks.append((SMALL_BRICK_BY_EXTENT[extent][0], 0, (cx + 0.5 - dx / 2.0, cy + 0.5 - dy / 2.0,
                                                                     z + 0.5 - dz / 2.0)))
                continue
            brick, yaw = SMALL_BRICK_BY_EXTENT[extent]
            bricks.append((brick, yaw, (cx + ex / 2.0 - dx / 2.0, cy + ey / 2.0 - dy / 2.0,
                                          z + thickness / 2.0 - dz / 2.0)))
        z += thickness
    out = tuple(bricks)
    _TILE_CACHE[key] = out
    return out


def is_large_part(part: str) -> bool:
    """True for canonical definition blocks whose box exceeds the 2 m construction grid."""
    p = PARTS[part]
    return not p.hangar and max(p.dims) >= 3


# ---------------------------------------------------------------------------
# Quaternion helpers (UE coordinate system, metres)
# ---------------------------------------------------------------------------

Quat = tuple[float, float, float, float]


def q_identity() -> Quat:
    return (0.0, 0.0, 0.0, 1.0)


def q_yaw(deg: float) -> Quat:
    h = math.radians(deg) * 0.5
    return (0.0, 0.0, math.sin(h), math.cos(h))


def q_axis_angle(axis: Sequence[float], deg: float) -> Quat:
    length = math.sqrt(sum(a * a for a in axis))
    ux, uy, uz = (a / length for a in axis)
    h = math.radians(deg) * 0.5
    s = math.sin(h)
    return (ux * s, uy * s, uz * s, math.cos(h))


def q_mul(a: Quat, b: Quat) -> Quat:
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    )


def q_rotate(q: Quat, v: Sequence[float]) -> tuple[float, float, float]:
    x, y, z, w = q
    vx, vy, vz = v
    tx = 2.0 * (y * vz - z * vy)
    ty = 2.0 * (z * vx - x * vz)
    tz = 2.0 * (x * vy - y * vx)
    return (
        vx + w * tx + (y * tz - z * ty),
        vy + w * ty + (z * tx - x * tz),
        vz + w * tz + (x * ty - y * tx),
    )


def q_is_axis_aligned(q: Quat, eps: float = 1e-4) -> bool:
    x, y, z, w = q
    # Yaw-only (rotation about Z) is what layouts use; allow 90/180/270 yaw.
    if abs(x) > eps or abs(y) > eps:
        return False
    # z == ±sin(45°) or 0 for multiples of 90°.
    return abs(z) < eps or abs(abs(z) - math.sqrt(0.5)) < 1e-3 or abs(abs(w) - math.sqrt(0.5)) < 1e-3


def q_is_upright_yaw(q: Quat, eps: float = 1e-3) -> bool:
    x, y, z, w = q
    return abs(x) < eps and abs(y) < eps


def q_snap_yaw(q: Quat) -> Quat:
    """Quantise a yaw-only quaternion to the nearest 90 degree turn (for overlap checks)."""
    x, y, z, w = q
    angle = 2.0 * math.atan2(z, w)
    turns = round(angle / (math.pi * 0.5))
    return q_yaw(math.degrees(turns * math.pi * 0.5))


# ---------------------------------------------------------------------------
# Blocks and design container
# ---------------------------------------------------------------------------

@dataclass
class Block:
    part: str
    pos: tuple[float, float, float]         # UE centre in metres
    dims: tuple[float, float, float]        # UE X,Y,Z in metres
    rot: Quat = field(default_factory=q_identity)
    material: str = ""
    entrance: int = 0
    cargo: list = field(default_factory=list)
    block_id: str = ""
    source_fields: dict | None = None

    def aabb(self) -> tuple[tuple[float, float, float], tuple[float, float, float]]:
        dx, dy, dz = self.dims
        corners = []
        for sx in (-dx / 2, dx / 2):
            for sy in (-dy / 2, dy / 2):
                for sz in (-dz / 2, dz / 2):
                    rx, ry, rz = q_rotate(self.rot, (sx, sy, sz))
                    corners.append((self.pos[0] + rx, self.pos[1] + ry, self.pos[2] + rz))
        mins = tuple(min(c[i] for c in corners) for i in range(3))
        maxs = tuple(max(c[i] for c in corners) for i in range(3))
        return mins, maxs

    def footprint_aabb(self) -> tuple[tuple[float, float], tuple[float, float]]:
        mins, maxs = self.aabb()
        return (mins[0], mins[1]), (maxs[0], maxs[1])

    def volume(self) -> float:
        return self.dims[0] * self.dims[1] * self.dims[2]


class Design:
    def __init__(self, name: str, kind: str):
        assert kind in ("base", "building")
        self.name = name
        self.kind = kind
        self.blocks: list[Block] = []
        self.core_id: str | None = None
        self.outpost: dict | None = None  # preserved verbatim for buildings
        self.display_name = name
        self.foundation_margin = 4.0
        self.foundation_override: dict | None = None

    # -- placement ---------------------------------------------------------
    def add(self, part: str, pos: Sequence[float], *, size: Sequence[float] | None = None,
            yaw: float = 0.0, rot: Quat | None = None, material: str = "",
            entrance: int = 0, cargo: list | None = None, block_id: str | None = None,
            source_fields: dict | None = None) -> Block:
        p = PARTS[part]
        dims = tuple(size) if size is not None else p.dims
        rotation = rot if rot is not None else (q_yaw(yaw) if yaw else q_identity())
        if material:
            if material not in MATERIALS:
                raise ValueError(f"unknown material {material}")
            if not p.supports_material:
                raise ValueError(f"{part} does not support material overrides")
        if p.hangar:
            if any(abs(d - round(d)) > 1e-6 for d in dims) or min(dims) < 3:
                raise ValueError("hangar dimensions must be integer metres >= 3")
            entrance = int(entrance)
        if size is None and is_large_part(part):
            return self._add_tiled(part, pos, rotation, material, entrance, cargo, block_id, source_fields)
        b = Block(part=part, pos=(float(pos[0]), float(pos[1]), float(pos[2])),
                  dims=(float(dims[0]), float(dims[1]), float(dims[2])), rot=rotation,
                  material=material, entrance=entrance, cargo=list(cargo or []),
                  block_id=block_id or "", source_fields=source_fields)
        self.blocks.append(b)
        return b

    def _add_tiled(self, part: str, pos: Sequence[float], rotation: Quat, material: str,
                   entrance: int, cargo: list | None, block_id: str | None,
                   source_fields: dict | None) -> Block:
        """Replace one canonical large part with the small definition bricks filling its box."""
        if not q_is_axis_aligned(rotation):
            raise ValueError(f"{part} must be yaw-rotated to tile it into small blocks")
        bricks = tile_large_part(PARTS[part].dims)
        created: list[Block] = []
        for index, (brick, brick_yaw, local_centre) in enumerate(bricks):
            offset = q_rotate(rotation, local_centre)
            world = (pos[0] + offset[0], pos[1] + offset[1], pos[2] + offset[2])
            brick_rotation = q_mul(rotation, q_yaw(brick_yaw)) if brick_yaw else rotation
            created.append(self.add(brick, world, rot=brick_rotation, material=material,
                                    cargo=cargo if index == 0 else None,
                                    block_id=block_id if index == 0 else None,
                                    source_fields=source_fields if index == 0 else None))
        return created[0]

    def fill(self, part: str, *, x: Sequence[float], y: Sequence[float], z: Sequence[float],
             material: str = "", skip: Iterable[tuple[float, float, float]] | None = None) -> None:
        """Fill a rectangular region with blocks of the part's own grid size.

        Ranges are (min, max) in metres and must be multiples of the part's
        dimensions; centres land at start + dim/2.
        """
        p = PARTS[part]
        dx, dy, dz = p.dims
        x0, x1 = x
        y0, y1 = y
        z0, z1 = z
        eps = 1e-6
        if abs((x1 - x0) / dx - round((x1 - x0) / dx)) > 1e-6 or abs((y1 - y0) / dy - round((y1 - y0) / dy)) > 1e-6 \
                or abs((z1 - z0) / dz - round((z1 - z0) / dz)) > 1e-6:
            raise ValueError(f"fill region {x},{y},{z} is not aligned to {part} grid {p.dims}")
        skip_set = set(skip or [])
        cx = x0 + dx * 0.5
        while cx < x1 - eps:
            cy = y0 + dy * 0.5
            while cy < y1 - eps:
                cz = z0 + dz * 0.5
                while cz < z1 - eps:
                    if (round(cx, 3), round(cy, 3), round(cz, 3)) not in skip_set:
                        self.add(part, (cx, cy, cz), material=material)
                    cz += dz
                cy += dy
            cx += dx

    def row(self, part: str, start: Sequence[float], step: Sequence[float], count: int, **kw) -> list[Block]:
        out = []
        for i in range(count):
            out.append(self.add(part, (start[0] + step[0] * i, start[1] + step[1] * i, start[2] + step[2] * i), **kw))
        return out

    def hangar(self, pos: Sequence[float], *, width: int, height: int, depth: int, yaw: float = 0.0,
               roof: bool = False, block_id: str | None = None) -> Block:
        """Hangar size is (width across door, height, depth along door axis)."""
        # UE dims = (depth, width, height).
        return self.add("Hangar", pos, size=(depth, width, height), yaw=yaw, entrance=1 if roof else 0,
                        block_id=block_id)

    def core(self, pos: Sequence[float], block_id: str = "core") -> Block:
        b = self.add("BaseCore", pos, block_id=block_id)
        self.core_id = block_id
        return b

    # -- geometry reports --------------------------------------------------
    def bounds(self) -> tuple[tuple[float, float, float], tuple[float, float, float]]:
        boxes = [b.aabb() for b in self.blocks]
        mins = tuple(min(b[0][i] for b in boxes) for i in range(3))
        maxs = tuple(max(b[1][i] for b in boxes) for i in range(3))
        return mins, maxs

    def foundation(self) -> dict:
        if self.foundation_override is not None:
            return dict(self.foundation_override)
        mins, maxs = self.bounds()
        m = self.foundation_margin
        # Foundation follows the existing demo convention: XY bounds plus a 4 m apron.
        min_x, max_x = math.floor(mins[0] - m), math.ceil(maxs[0] + m)
        min_y, max_y = math.floor(mins[1] - m), math.ceil(maxs[1] + m)
        return {
            "width": max_y - min_y,
            "length": max_x - min_x,
            "offsetX": min_y + 2,
            "offsetZ": min_x + 2,
        }

    def counts(self) -> dict[str, int]:
        out: dict[str, int] = {}
        for b in self.blocks:
            out[b.part] = out.get(b.part, 0) + 1
        return out

    def metrics(self) -> dict:
        mins, maxs = self.bounds()
        counts = self.counts()
        hangar_vol = sum(b.volume() for b in self.blocks if b.part == "Hangar")
        other_vol = sum(b.volume() for b in self.blocks if b.part != "Hangar")
        hangar_fp = 0.0
        for b in self.blocks:
            if b.part == "Hangar":
                lo, hi = b.footprint_aabb()
                hangar_fp += (hi[0] - lo[0]) * (hi[1] - lo[1])
        foundation = self.foundation()
        foundation_area = foundation["width"] * foundation["length"]
        hangars = [b for b in self.blocks if b.part == "Hangar"]
        grid_hangars = []
        shell_tiles = 0
        for h in hangars:
            # UE dims: X=depth, Y=width, Z=height
            shell_tiles += hangar_tiles(int(h.dims[0]), int(h.dims[1]), int(h.dims[2]), h.entrance == 1)
            grid_hangars.append({"depth": int(h.dims[0]), "width": int(h.dims[1]), "height": int(h.dims[2]),
                                 "roof": h.entrance == 1,
                                 "pos": h.pos, "yaw": round(math.degrees(2 * math.atan2(h.rot[2], h.rot[3])), 1)})
        return {
            "name": self.name,
            "kind": self.kind,
            "blocks": len(self.blocks),
            "bounds_m": {"x": (round(mins[0], 2), round(maxs[0], 2)),
                         "y": (round(mins[1], 2), round(maxs[1], 2)),
                         "z": (round(mins[2], 2), round(maxs[2], 2))},
            "height_m": round(maxs[2], 2),
            "turrets": counts.get("Turret", 0),
            "repair_bots": counts.get("RepairBotContianer", 0),
            "collection_bots": counts.get("CollectionBotContainer", 0),
            "generators": counts.get("PowerGeneratingUnit", 0),
            "relays": counts.get("PowerTransmissionDevice", 0),
            "hangars": grid_hangars,
            "hangar_shell_tiles": shell_tiles,
            "runtime_modules_estimate": len(self.blocks) - len(hangars) + shell_tiles,
            "hangar_volume_m3": round(hangar_vol, 1),
            "other_volume_m3": round(other_vol, 1),
            "other_share_pct": round(100.0 * other_vol / max(1e-9, hangar_vol + other_vol), 1),
            "hangar_footprint_m2": round(hangar_fp, 1),
            "foundation_area_m2": foundation_area,
            "hangar_share_of_foundation_pct": round(100.0 * hangar_fp / max(1e-9, foundation_area), 1),
            "foundation": foundation,
            "counts": counts,
        }

    # -- validation --------------------------------------------------------
    def validate(self, *, require_power: bool = True, require_core: bool = True,
                 check_overlap: bool = True, check_hangar_clearance: bool = True) -> list[str]:
        errors: list[str] = []
        if self.kind == "base" and require_core:
            if not self.core_id:
                errors.append("base core not set")
            cores = [b for b in self.blocks if b.part == "BaseCore"]
            if len(cores) != 1:
                errors.append(f"expected exactly one BaseCore, found {len(cores)}")
            elif cores[0].block_id != self.core_id:
                errors.append("BaseCore id does not match core_id")
        if self.kind == "building":
            if any(b.part == "BaseCore" for b in self.blocks):
                errors.append("building cannot contain BaseCore")
            if any(b.part == "Cockpit" for b in self.blocks):
                errors.append("building cannot contain Cockpit")
        if self.kind == "base" and any(b.part == "Cockpit" for b in self.blocks):
            errors.append("base cannot contain Cockpit")

        # Sizes: integer grid cells 1..64.
        definitions_dir = os.path.join(ROOT, "Content", "BTB", "Data", "Parts", "Definitions")
        missing_assets = {b.part for b in self.blocks
                          if not os.path.exists(os.path.join(definitions_dir, f"DA_Part_{b.part}.uasset"))}
        for part in sorted(missing_assets):
            errors.append(f"{part}: no DA_Part_{part}.uasset in Content/BTB/Data/Parts/Definitions")
        for b in self.blocks:
            for d in b.dims:
                if d < 1 or d > 64 or abs(d - round(d)) > 1e-6:
                    errors.append(f"{b.block_id or b.part}: invalid dimension {d}")
            # V5 rule: example modules may only use definition parts with every side < 3 m.
            # Hangars are the authored functional DA_Part_Hangar instances (sized by their bay).
            if b.part != "Hangar" and (is_large_part(b.part) or max(b.dims) >= 3):
                errors.append(f"{b.block_id or b.part}: {b.part} has a side >= 3 m; "
                              f"replace it with a 1x1x1/2x1x1/2x2x1/2x2x2 definition brick")

        # Floor: no module may extend below the ground.
        mins, maxs = self.bounds()
        if mins[2] < -0.01:
            errors.append(f"module extends below floor: min Z = {mins[2]:.2f} m")
        if maxs[2] > 90:
            errors.append(f"design is {maxs[2]:.1f} m tall; keep below 90 m for deployability")

        # Overlap (axis-aligned + 90-degree yaw boxes are checked exactly).
        if check_overlap:
            boxes = [(b, *b.aabb()) for b in self.blocks]
            tol = 0.02
            # Spatial hash keeps the check near-linear for the 20k-30k brick bases produced by the
            # V5 small-part rule (the old all-pairs loop was fine for 1-2k modules only).
            cell = 4.0
            buckets: dict[tuple[int, int, int], list[int]] = {}

            def cells_of(lo, hi):
                for ix in range(math.floor(lo[0] / cell), math.floor((hi[0] - 1e-6) / cell) + 1):
                    for iy in range(math.floor(lo[1] / cell), math.floor((hi[1] - 1e-6) / cell) + 1):
                        for iz in range(math.floor(lo[2] / cell), math.floor((hi[2] - 1e-6) / cell) + 1):
                            yield (ix, iy, iz)

            for i, (bi, lo_i, hi_i) in enumerate(boxes):
                keys = list(cells_of(lo_i, hi_i))
                seen: set[int] = set()
                for key in keys:
                    for j in buckets.get(key, ()):
                        if j in seen:
                            continue
                        seen.add(j)
                        bj, lo_j, hi_j = boxes[j]
                        overlap = all(min(hi_i[k], hi_j[k]) - max(lo_i[k], lo_j[k]) > tol for k in range(3))
                        if overlap:
                            errors.append(
                                f"overlap: {bi.part}@{tuple(round(v, 2) for v in bi.pos)} [{bi.block_id}] vs "
                                f"{bj.part}@{tuple(round(v, 2) for v in bj.pos)} [{bj.block_id}]")
                            if len(errors) > 40:
                                return errors
                for key in keys:
                    buckets.setdefault(key, []).append(i)

        # Hangar rules.
        hangars = [b for b in self.blocks if b.part == "Hangar"]
        if not hangars and self.kind == "base":
            errors.append("no hangar found")
        if len(hangars) > 6:
            errors.append(f"{len(hangars)} hangars; max 6")
        for h in hangars:
            w, hh, d = h.dims[1], h.dims[2], h.dims[0]
            if not (w >= 3 and hh >= 2 and d >= 3):
                errors.append(f"hangar {h.block_id}: clear space below 3x2x3 m")
            if not q_is_upright_yaw(h.rot):
                errors.append(f"hangar {h.block_id}: not upright")
            if w % 2 or hh % 2 or d % 2:
                errors.append(f"hangar {h.block_id}: dimensions must be even (got {d}x{w}x{hh})")
            if not (4 <= w <= 64 and 4 <= hh <= 64 and 4 <= d <= 64):
                errors.append(f"hangar {h.block_id}: size outside 4..64 m")
            lo, hi = h.aabb()
            if lo[2] < -0.01:
                errors.append(f"hangar {h.block_id}: extends below floor")

        # Power replica.
        if require_power:
            errors.extend(self._validate_power())

        # Hangar approach clearance for base layouts (also useful for buildings).
        if check_hangar_clearance and self.kind == "base" and hangars:
            errors.extend(self._validate_hangar_clearance())
        return errors

    def _validate_power(self) -> list[str]:
        errors: list[str] = []
        nodes = []
        for i, b in enumerate(self.blocks):
            p = PARTS[b.part]
            if p.power == "none":
                continue
            nodes.append({"idx": i, "role": p.power, "pos": b.pos, "output": p.output,
                          "range": p.power_range, "conn": p.connection_range,
                          "min": p.min_work, "std": p.standard_work})
        if not nodes:
            return ["no power nodes"]
        gens = [n for n in nodes if n["role"] == "generator"]
        relays = [n for n in nodes if n["role"] == "relay"]
        loads = [n for n in nodes if n["role"] == "load"]
        if not gens:
            errors.append("no generator")
        if loads and not relays:
            errors.append("loads exist without relays")
        # Relay adjacency and generator membership (box range per axis).
        def within(a, b, r):
            return all(abs(a[k] - b[k]) * 100.0 <= r + 1e-6 for k in range(3))

        comp_gen: set[int] = set()
        powered_output = 0.0
        comps = []
        relay_visited = [False] * len(relays)
        for ri in range(len(relays)):
            if relay_visited[ri]:
                continue
            stack = [ri]
            relay_visited[ri] = True
            rset: set[int] = set()
            gset: set[int] = set()
            while stack:
                cur = stack.pop()
                rset.add(cur)
                for gi, g in enumerate(gens):
                    if within(relays[cur]["pos"], g["pos"], relays[cur]["conn"]) and gi not in gset:
                        gset.add(gi)
                        for rj in range(len(relays)):
                            if not relay_visited[rj] and within(g["pos"], relays[rj]["pos"], relays[rj]["conn"]):
                                relay_visited[rj] = True
                                stack.append(rj)
                for rj in range(len(relays)):
                    if not relay_visited[rj] and within(relays[cur]["pos"], relays[rj]["pos"],
                                                        min(relays[cur]["conn"], relays[rj]["conn"])):
                        relay_visited[rj] = True
                        stack.append(rj)
            comps.append((rset, gset))
        for rset, gset in comps:
            output = sum(gens[g]["output"] for g in gset)
            for g in gset:
                comp_gen.add(g)
            powered_output += output
        for gi, g in enumerate(gens):
            if gi not in comp_gen:
                errors.append(f"generator at {tuple(round(v, 1) for v in g['pos'])} not connected to any relay")
        for li, load in enumerate(loads):
            covered = [ci for ci, (rset, gset) in enumerate(comps)
                       if any(within(load["pos"], relays[r]["pos"], relays[r]["range"]) for r in rset)]
            demand = max(load["min"], load["std"])
            if not covered:
                errors.append(f"load {self.blocks[load['idx']].part}@{tuple(round(v, 1) for v in load['pos'])} "
                              f"[{self.blocks[load['idx']].block_id}] not covered by any powered relay")
                continue
            # Supply each load from the sum of powered components covering it.
            total_output = sum(sum(gens[g]["output"] for g in comps[ci][1]) for ci in covered)
            if total_output + 1e-6 < demand:
                errors.append(f"load {self.blocks[load['idx']].part}@{tuple(round(v, 1) for v in load['pos'])} "
                              f"has {total_output:.0f} power < {demand:.0f}")
        # Global output check on the total grid demand (all loads as Demo test requests them).
        total_demand = sum(max(l["min"], l["std"]) for l in loads)
        if powered_output + 1e-6 < total_demand:
            errors.append(f"powered generator output {powered_output:.0f} < total demand {total_demand:.0f}")
        return errors

    def _hangar_path(self, h: Block):
        """Return (approach, dock, forward, up) in UE metres for a hangar block."""
        w, hh, d = h.dims[1], h.dims[2], h.dims[0]
        yaw = 2.0 * math.atan2(h.rot[2], h.rot[3])
        forward = q_rotate(h.rot, (1, 0, 0))
        up = (0.0, 0.0, 1.0)
        center = h.pos
        dock = (center[0], center[1], center[2] - hh * 0.5 + 1.5)
        if h.entrance == 1:
            approach = (center[0], center[1], center[2] + hh * 0.5 + 16.0)
        else:
            approach = (dock[0] + forward[0] * (d * 0.5 + 16.0),
                        dock[1] + forward[1] * (d * 0.5 + 16.0),
                        dock[2])
        return approach, dock, forward, up

    def _validate_hangar_clearance(self) -> list[str]:
        errors: list[str] = []
        hangars = [b for b in self.blocks if b.part == "Hangar"]
        others = [b for b in self.blocks if b.part != "Hangar"]
        for h in hangars:
            approach, dock, forward, up = self._hangar_path(h)
            w, hh, d = h.dims[1], h.dims[2], h.dims[0]
            # Corridor: from 6 m ahead of the dock to approach + 8 m beyond it.
            seg_start = (dock[0] + forward[0] * (d * 0.5 - 2.0), dock[1] + forward[1] * (d * 0.5 - 2.0), dock[2])
            if h.entrance == 1:
                seg_start = (dock[0], dock[1], dock[2] + hh * 0.5 - 2.0)
            end = approach
            extra = 1.0
            steps = 24
            half_h = max(6.0, w * 0.5 + 2.0)
            half_v = max(6.0, hh * 0.5 + 3.0)
            blocked = 0
            for s in range(steps + extra.__int__()):
                t = s / (steps - 1)
                px = seg_start[0] + (end[0] - seg_start[0]) * t
                py = seg_start[1] + (end[1] - seg_start[1]) * t
                pz = seg_start[2] + (end[2] - seg_start[2]) * t
                for b in others:
                    lo, hi = b.aabb()
                    # Conservative box around the sample point: half_h on the two axes perpendicular to forward,
                    # half_v on the vertical axis (or horizontal plane for roof shafts).
                    if h.entrance == 1:
                        x0, x1, y0, y1 = px - half_h, px + half_h, py - half_h, py + half_h
                    else:
                        # perpendicular horizontal axis = cross(up, forward)
                        sx = abs(forward[1]) * half_h + abs(forward[0]) * 4.0
                        sy = abs(forward[0]) * half_h + abs(forward[1]) * 4.0
                        x0, x1, y0, y1 = px - sx, px + sx, py - sy, py + sy
                    z0, z1 = pz - half_v, pz + half_v
                    if min(hi[0], x1) - max(lo[0], x0) > 0.5 and min(hi[1], y1) - max(lo[1], y0) > 0.5 \
                            and min(hi[2], z1) - max(lo[2], z0) > 0.5:
                        blocked += 1
                        break
                if blocked:
                    break
            if blocked:
                errors.append(
                    f"hangar {h.block_id} at {tuple(round(v, 1) for v in h.pos)}: approach corridor to "
                    f"{tuple(round(v, 1) for v in approach)} is obstructed")
            else:
                # Front bays launch by climbing from Approach to Station (Approach + 14 m); roof bays
                # hand over into the vertical shaft above Approach. Keep a clear column above the
                # approach point so the launch hand-off never clips a nearby tower or overhang.
                if h.entrance == 1:
                    z0, z1 = approach[2] - 2.0, approach[2] + 10.0
                else:
                    z0, z1 = approach[2] - 6.0, approach[2] + 16.0
                for b in others:
                    lo, hi = b.aabb()
                    if min(hi[0], approach[0] + half_h) - max(lo[0], approach[0] - half_h) > 0.5 and \
                            min(hi[1], approach[1] + half_h) - max(lo[1], approach[1] - half_h) > 0.5 and \
                            min(hi[2], z1) - max(lo[2], z0) > 0.5:
                        errors.append(
                            f"hangar {h.block_id} at {tuple(round(v, 1) for v in h.pos)}: launch/approach "
                            f"column above {tuple(round(v, 1) for v in approach)} is obstructed by "
                            f"{b.part}@{tuple(round(v, 1) for v in b.pos)}")
                        break
        return errors

    # -- serialisation -----------------------------------------------------
    def _block_json(self, b: Block) -> dict:
        p = PARTS[b.part]
        x, y, z = b.pos
        qx, qy, qz, qw = b.rot
        base = {
            "id": b.block_id,
            "posX": round(y, 4),
            "posY": round(z, 4),
            "posZ": round(x, 4),
            "x": int(round(b.dims[1])),
            "y": int(round(b.dims[2])),
            "z": int(round(b.dims[0])),
            "rotX": round(qy, 8),
            "rotY": round(qz, 8),
            "rotZ": round(qx, 8),
            "rotW": round(qw, 8),
            "hangarEntrance": int(b.entrance),
            "hangarOwnerId": "",
            "cargo": b.cargo,
            "materialId": b.material,
        }
        if self.kind == "building":
            out = {"id": base["id"], "resourcePath": p.legacy, "posX": base["posX"], "posY": base["posY"],
                   "posZ": base["posZ"], "x": base["x"], "y": base["y"], "z": base["z"],
                   "rotX": base["rotX"], "rotY": base["rotY"], "rotZ": base["rotZ"], "rotW": base["rotW"],
                   "hangarEntrance": base["hangarEntrance"], "hangarOwnerId": "", "cargo": [], "materialId": base["materialId"]}
        else:
            out = {"id": base["id"], "posX": base["posX"], "posY": base["posY"], "posZ": base["posZ"],
                   "x": base["x"], "y": base["y"], "z": base["z"], "rotX": base["rotX"], "rotY": base["rotY"],
                   "rotZ": base["rotZ"], "rotW": base["rotW"], "hangarEntrance": base["hangarEntrance"],
                   "hangarOwnerId": "", "cargo": [], "partId": p.part_id, "materialId": base["materialId"]}
        if b.source_fields:
            merged = dict(b.source_fields)
            merged.update(out)
            out = merged
        return out

    def assign_ids(self, prefix: str = "demo") -> None:
        serial = 0
        used = {b.block_id for b in self.blocks if b.block_id}
        for b in self.blocks:
            if not b.block_id:
                while True:
                    cand = f"{prefix}-{serial}"
                    serial += 1
                    if cand not in used:
                        break
                b.block_id = cand
                used.add(cand)

    def to_json_text(self) -> str:
        self.assign_ids()
        foundation = self.foundation()
        lines = [json.dumps(self._block_json(b), separators=(",", ":"), ensure_ascii=False) for b in self.blocks]
        if self.kind == "base":
            head = {"schemaVersion": 1, "designId": self.name, "displayName": self.display_name,
                    "siegeCoreId": self.core_id, "foundation": foundation}
            head_txt = json.dumps(head, separators=(",", ":"), ensure_ascii=False)
            return head_txt[:-1] + ',"blocks":[\n' + ",\n".join(lines) + "]}\n"
        # Building: blocks, foundation, outpost (preserved).
        outpost = self.outpost if self.outpost is not None else {
            "enabled": False, "garrison": [], "activationDistance": 45.0}
        tail = json.dumps({"foundation": foundation, "outpost": outpost}, separators=(",", ":"), ensure_ascii=False)
        return '{"blocks":[\n' + ",\n".join(lines) + "]," + tail[1:] + "\n"

    def write(self, path: str | None = None) -> str:
        if path is None:
            folder = "Bases" if self.kind == "base" else "Buildings"
            path = os.path.join(ROOT, "Content", "Demo", folder, f"{self.name}.json")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        text = self.to_json_text()
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        return path


# ---------------------------------------------------------------------------
# Loading existing designs (for preserving outposts / inspecting)
# ---------------------------------------------------------------------------

def load_json(path: str) -> dict:
    with open(path, encoding="utf-8-sig") as f:
        return json.load(f)


def load_design_blocks(path: str) -> tuple[str, list[Block], dict]:
    """Load a design JSON into Blocks (for metrics/inspection)."""
    raw = load_json(path)
    blocks: list[Block] = []
    kind = "base" if "siegeCoreId" in raw else "building"
    for row in raw.get("blocks", []):
        if kind == "base":
            part_key = next((p.key for p in PARTS.values() if p.part_id == row.get("partId")), None)
        else:
            rp = row.get("resourcePath", "")
            part_key = SHORT_TO_KEY.get(rp) or LEGACY_TO_KEY.get(rp)
            if part_key is None:
                short = rp.replace("Assets/Resources/", "")
                part_key = SHORT_TO_KEY.get(short)
        if part_key is None:
            raise ValueError(f"unknown part in {path}: {row.get('partId') or row.get('resourcePath')}")
        dims = (float(row["z"]), float(row["x"]), float(row["y"]))
        pos = (float(row["posZ"]), float(row["posX"]), float(row["posY"]))
        rot = (float(row.get("rotZ", 0)), float(row.get("rotX", 0)), float(row.get("rotY", 0)),
               float(row.get("rotW", 1)))
        blocks.append(Block(part=part_key, pos=pos, dims=dims, rot=rot,
                            material=row.get("materialId", ""), entrance=int(row.get("hangarEntrance", 0)),
                            block_id=row.get("id", "")))
    return kind, blocks, raw


def design_from_file(path: str) -> Design:
    kind, blocks, raw = load_design_blocks(path)
    name = raw.get("designId") or os.path.splitext(os.path.basename(path))[0]
    d = Design(name, kind)
    d.blocks = blocks
    d.outpost = raw.get("outpost")
    d.core_id = raw.get("siegeCoreId")
    d.display_name = raw.get("displayName", name)
    # Preserve authored foundation margin by reading it back into the margin approximation (not used for saving).
    return d


def hangar_tiles(depth: int, width: int, height: int, roof: bool) -> int:
    """Mirror of BTB::Siege::HangarTileCount: 2x2x1 shell bricks generated at deploy time."""
    w, h, d = (width, depth, height) if roof else (width, height, depth)
    return w * d // 2 + (h - 2) * d // 2 + (w - 2) * (h - 2) // 4


# ---------------------------------------------------------------------------
# Reporting CLI
# ---------------------------------------------------------------------------

def report_designs(paths: Sequence[str] | None = None, *, verbose: bool = False) -> dict:
    if paths is None:
        paths = []
        for folder in ("Buildings", "Bases"):
            base = os.path.join(ROOT, "Content", "Demo", folder)
            for f in sorted(os.listdir(base)):
                if f.endswith(".json"):
                    paths.append(os.path.join(base, f))
    summary = {}
    for path in paths:
        d = design_from_file(path)
        m = d.metrics()
        errors = d.validate()
        summary[m["name"]] = {"metrics": m, "errors": errors}
        print(f"\n=== {m['name']} ({m['kind']}) blocks={m['blocks']} height={m['height_m']}m")
        print(f"    turrets={m['turrets']} repair={m['repair_bots']} collect={m['collection_bots']} "
              f"gen={m['generators']} relay={m['relays']}")
        print(f"    hangars={[(h['depth'], h['width'], h['height'], 'roof' if h['roof'] else 'front') for h in m['hangars']]}")
        print(f"    runtime_modules_estimate={m['runtime_modules_estimate']} (hangar shell tiles={m['hangar_shell_tiles']})")
        print(f"    hangar_vol={m['hangar_volume_m3']} other_vol={m['other_volume_m3']} "
              f"other_share={m['other_share_pct']}% hangar_fp={m['hangar_footprint_m2']}m2 "
              f"foundation={m['foundation_area_m2']}m2 hangar_fp_share={m['hangar_share_of_foundation_pct']}%")
        print(f"    bounds={m['bounds_m']} foundation={m['foundation']}")
        if errors:
            print(f"    ERRORS ({len(errors)}):")
            for e in errors[: (40 if verbose else 8)]:
                print("      -", e)
        else:
            print("    OK")
    return summary


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("paths", nargs="*")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()
    report_designs(args.paths or None, verbose=args.verbose)
