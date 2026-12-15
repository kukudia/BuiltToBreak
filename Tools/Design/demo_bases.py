"""Reproducible generator for the three bundled Base example Designs (V4).

Run with the project's bundled Python:

    python Tools/Design/demo_bases.py            # writes Content/Demo/Bases/*.json
    python Tools/Design/demo_design.py --verbose # validates + reports metrics

Concepts (all three are multi-level fortress "sandbox" bases):

* Harbor  (2 bays): twin heavy front bays under two 41 m bastions, a three-step
  ziggurat ward (floors 7 / 14 / 21 m), central keep with a 48 m crown, rear
  treasury and ramparted first ward. 120 m deep x 100 m wide, 48 m tall.
* Citadel (4 bays): twin heavy front bays plus two roof-entry lift bays on 6 m
  launch cradles behind the ziggurat, gate rampart on the first ward. 136 m
  deep x 108 m wide, 54 m tall.
* Crown   (6 bays): twin heavy +X bays, two flank bays facing +/-Y, two roof
  lift bays, a five-step keep at 60 m and a buttressed forecourt apron. 168 m
  deep x 128 m wide, 60 m tall.

Shared defence kit
------------------
Every base has twelve 16 x 16 m "battery redoubts". Each redoubt is a two-tier
fighting platform:

* lower 16 x 16 m deck: 4 corner turrets on stone plinths, 4 edge turrets,
  28 service bots in the covered central aisle (14 RepairBotContianer +
  14 CollectionBotContainer), 2 generators under the mezzanine;
* raised 12 x 12 m mezzanine: 4 relay pylons, 8 turrets (4 corners over the
  support columns + 4 edge), reached visually by the pylon/column supports.

Per redoubt: 16 Turret, 14 RepairBotContianer, 14 CollectionBotContainer,
2 PowerGeneratingUnit, 4 PowerTransmissionDevice. 12 redoubts give exactly
192 / 168 / 168 loads. Each redoubt is a self-powered 8000-output component
covering 6480 demand; the four relays at (+/-4, +/-4, deck+3.5) each cover a
+/-5 m box, and every turret/bot sits inside at least one of those boxes.
Redoubts are placed on the outer edges of the T1 and T2 terraces and on the
tower tops, so their outer rows face open air (higher tiers and the keep always
sit inward of a deck); see Tools/Design/Bases-Design.md for the line-of-sight
and launch-clearance audit.

A separate 16 x 16 m "treasury" pad (2 generators, 1 relay, 4 CargoHold,
4 CoinHold, 4 TechnologyHold) covers the holds. Generators: 24 + 2 = 26
(104,000 output vs 78,000 demand). The vault sits on T2 (Harbor) or T3
(Citadel, Crown) near the keep.

Architecture kit: 6 m solid Armor2x6x16 / Armor12x6x2 courses form the terraces
and keeps (one course per 7 m level: 6 m armor + 1 m structure deck), so the
tiers are massive masonry with few modules instead of 2x2x2 fill. Stone
machicolation galleries ring the towers at 24-26 m; stone merlons crown the
ramparts and every terrace edge; wood/glass gatehouses, metal/glass beacon
piers and lamp posts, and a stone + glass lantern cap over the keep give the
material hierarchy. The BaseCore is enclosed in the keep's top armored room,
directly below the solid roof slab and lantern cap, so a vertical trace from
above always hits a non-core base module first.

Geometry conventions: X = depth (front / open air = +X), Y = width, Z = up.
Hangars are appended to the design before any other module so that bay slots
follow the block order: front-entry bays always come first, roof-entry lift
bays last. Hangars face open air on the base perimeter; every front approach
corridor lies outside the built mass and every roof lift sits in an open
vertical shaft (the lift cradles are placed outside the validator's shaft
column).
"""

from __future__ import annotations

import os
import sys

sys.setrecursionlimit(20000)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import demo_design as dd  # noqa: E402

BASE_DIR = os.path.join(dd.ROOT, "Content", "Demo", "Bases")


# ---------------------------------------------------------------------------
# Tiling helpers for the 1 m deck plates and 6 m armor courses
# ---------------------------------------------------------------------------

# (part, footprint X, footprint Y, yaw) - all 1 m thick horizontal structure plates.
_PLATE_PIECES = [
    ("Structure_12x1x10", 10, 12, 0),
    ("Structure_12x1x10", 12, 10, 90),
    ("Structure_10x1x8", 8, 10, 0),
    ("Structure_10x1x8", 10, 8, 90),
    ("Structure_8x1x8", 8, 8, 0),
    ("Structure_4x1x2", 2, 4, 0),
    ("Structure_4x1x2", 4, 2, 90),
]

_PLATE_CACHE: dict[tuple[int, int], list[tuple[str, float, float, int]]] = {}


def tile_plates(x0: float, x1: float, y0: float, y1: float) -> list[tuple[str, float, float, int]]:
    """Exact-cover an even-metre rectangle with 1 m structure plates.

    Returns ``(part, centre_x, centre_y, yaw)`` tuples at z=0 (caller offsets z).
    Uses a largest-first exact cover on a 2 m grid; results are cached per size.
    """
    w = int(round(x1 - x0))
    h = int(round(y1 - y0))
    if w <= 0 or h <= 0 or w % 2 or h % 2:
        raise ValueError(f"plate region {x0}..{x1} x {y0}..{y1} must be positive even metres")
    key = (w, h)
    if key not in _PLATE_CACHE:
        nx, ny = w // 2, h // 2
        cells = [(p, dx // 2, dy // 2, yaw) for p, dx, dy, yaw in _PLATE_PIECES]
        grid = [[False] * ny for _ in range(nx)]
        placed: list[tuple[str, float, float, int]] = []
        nodes = [0]

        def solve() -> bool:
            nodes[0] += 1
            if nodes[0] > 400000:
                raise RuntimeError(f"plate tiling {w}x{h} exceeded search budget")
            for ix in range(nx):
                for iy in range(ny):
                    if grid[ix][iy]:
                        continue
                    for part, dx, dy, yaw in cells:
                        if ix + dx > nx or iy + dy > ny:
                            continue
                        ok = True
                        for k in range(dx):
                            row = grid[ix + k]
                            for l in range(dy):
                                if row[iy + l]:
                                    ok = False
                                    break
                            if not ok:
                                break
                        if not ok:
                            continue
                        for k in range(dx):
                            row = grid[ix + k]
                            for l in range(dy):
                                row[iy + l] = True
                        placed.append((part, (ix + dx * 0.5) * 2.0, (iy + dy * 0.5) * 2.0, yaw))
                        if solve():
                            return True
                        placed.pop()
                        for k in range(dx):
                            row = grid[ix + k]
                            for l in range(dy):
                                row[iy + l] = False
                    return False
            return True

        if not solve():
            raise RuntimeError(f"no plate tiling for {w}x{h}")
        _PLATE_CACHE[key] = placed
    return [(p, x0 + cx, y0 + cy, yaw) for p, cx, cy, yaw in _PLATE_CACHE[key]]


def _combos(length: int) -> list[tuple[int, int]]:
    """Ways to write ``length`` as 16*a + 12*b, preferring more 16 m plates."""
    out = []
    for n16 in range(length // 16, -1, -1):
        rem = length - 16 * n16
        if rem % 12 == 0:
            out.append((n16, rem // 12))
    return out


def tile_armor(x0: float, x1: float, y0: float, y1: float) -> list[tuple[str, float, float, int]]:
    """Exact-cover an even-metre rectangle with 6 m tall combat armor plates.

    Rows run along X using Armor2x6x16 (16 m) and Armor12x6x2 yaw 90 (12 m);
    if the X span cannot be composed, columns run along Y instead. Alternating
    rows are laid in opposite order for a brick-bond appearance.
    """
    w = int(round(x1 - x0))
    h = int(round(y1 - y0))
    if w <= 0 or h <= 0 or w % 2 or h % 2:
        raise ValueError(f"armor region {x0}..{x1} x {y0}..{y1} must be positive even metres")
    out: list[tuple[str, float, float, int]] = []
    if _combos(w) and h % 2 == 0:
        n16, n12 = _combos(w)[0]
        for row in range(h // 2):
            y = y0 + 2 * row + 1
            if row % 2 == 0:
                order = [("Armor2x6x16", 16, 0)] * n16 + [("Armor12x6x2", 12, 90)] * n12
            else:
                order = [("Armor12x6x2", 12, 90)] * n12 + [("Armor2x6x16", 16, 0)] * n16
            x = x0
            for part, length, yaw in order:
                out.append((part, x + length * 0.5, y, yaw))
                x += length
        return out
    if _combos(h) and w % 2 == 0:
        n16, n12 = _combos(h)[0]
        for col in range(w // 2):
            x = x0 + 2 * col + 1
            if col % 2 == 0:
                order = [("Armor2x6x16", 16, 90)] * n16 + [("Armor12x6x2", 12, 0)] * n12
            else:
                order = [("Armor12x6x2", 12, 0)] * n12 + [("Armor2x6x16", 16, 90)] * n16
            y = y0
            for part, length, yaw in order:
                out.append((part, x, y + length * 0.5, yaw))
                y += length
        return out
    raise ValueError(f"armor region {w}x{h} cannot be tiled with 16/12 m plates")


# ---------------------------------------------------------------------------
# Fortress kit
# ---------------------------------------------------------------------------


class BaseBuilder:
    def __init__(self, design_id: str, display_name: str):
        self.d = dd.Design(design_id, "base")
        self.d.display_name = display_name

    # -- primitives --------------------------------------------------------
    def add(self, part: str, pos, **kw):
        return self.d.add(part, pos, **kw)

    def slab(self, x0: float, x1: float, y0: float, y1: float, z_top: float) -> None:
        """Lay a 1 m thick deck of structure plates with its walking surface at ``z_top``."""
        for part, cx, cy, yaw in tile_plates(x0, x1, y0, y1):
            self.d.add(part, (cx, cy, z_top - 0.5), yaw=yaw)

    def armor_rect(self, x0: float, x1: float, y0: float, y1: float, z0: float, height: float = 6.0) -> None:
        """Fill a rectangle with 6 m tall armor courses starting at ``z0``."""
        if height != 6.0:
            raise ValueError("armor courses are 6 m tall")
        for part, cx, cy, yaw in tile_armor(x0, x1, y0, y1):
            self.d.add(part, (cx, cy, z0 + height * 0.5), yaw=yaw)

    def merlons_x(self, x: float, ys, z_top: float, material: str = "stone") -> None:
        """2x2x2 merlons along an X-facing wall (wall runs along Y)."""
        for y in ys:
            self.d.add("2x2x2", (x, y, z_top + 1.0), material=material)

    def merlons_y(self, y: float, xs, z_top: float, material: str = "stone") -> None:
        """2x2x2 merlons along a Y-facing wall (wall runs along X)."""
        for x in xs:
            self.d.add("2x2x2", (x, y, z_top + 1.0), material=material)


def add_battery(b: BaseBuilder, cx: float, cy: float, z0: float, *, base_slab: bool = False) -> None:
    """16 x 16 m two-tier defense redoubt. See module docstring for its load count."""
    if base_slab:
        b.slab(cx - 8, cx + 8, cy - 8, cy + 8, z0)

    # Generators under the mezzanine; 2 x 4000 output for the redoubt's 6480 demand.
    b.add("PowerGeneratingUnit", (cx - 4, cy, z0 + 1))
    b.add("PowerGeneratingUnit", (cx + 4, cy, z0 + 1))

    # Mezzanine support columns (2 x 2 x 2, two stacked => z0..z0+2) and the 12 x 12 deck above.
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add("2x2x2", (cx + 5 * sx, cy + 5 * sy, z0 + 1), material="metal")
    b.slab(cx - 6, cx + 6, cy - 6, cy + 6, z0 + 3)

    # Relay pylons and the 8 upper turrets.
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add("PowerTransmissionDevice", (cx + 4 * sx, cy + 4 * sy, z0 + 3.5))
            b.add("Turret", (cx + 5 * sx, cy + 5 * sy, z0 + 3.5))
            # Lower corner turret on a stone plinth outside the mezzanine.
            b.add("2x2x2", (cx + 7 * sx, cy + 7 * sy, z0 + 1), material="stone")
            b.add("Turret", (cx + 7 * sx, cy + 7 * sy, z0 + 2.5))
    for dx, dy in ((5, 0), (-5, 0), (0, 5), (0, -5)):
        b.add("Turret", (cx + dx, cy + dy, z0 + 3.5))

    # Lower edge turrets.
    for dx, dy in ((0, 7), (0, -7), (7, 0), (-7, 0)):
        b.add("Turret", (cx + dx, cy + dy, z0 + 0.5))

    # Service bay: 14 RepairBotContianer + 14 CollectionBotContainer in the covered aisle.
    for y in (-7, -6, -5, -4, -3, -2, -1, 1, 2, 3, 4, 5, 6, 7):
        b.add("RepairBotContianer", (cx - 1, cy + y, z0 + 0.5))
        b.add("CollectionBotContainer", (cx + 1, cy + y, z0 + 0.5))


def add_vault(b: BaseBuilder, cx: float, cy: float, z: float) -> None:
    """16 x 16 m treasury pad on a tier floor: 12 holds, 2 generators, 1 relay."""
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add("CargoHold", (cx + 3 * sx, cy + 3 * sy, z + 1))
            b.add("2x2x2", (cx + 7 * sx, cy + 7 * sy, z + 1), material="stone")
    # Generators on one diagonal, metal store crates on the other so the pad reads as a strongbox.
    b.add("PowerGeneratingUnit", (cx - 5, cy - 5, z + 1))
    b.add("PowerGeneratingUnit", (cx + 5, cy + 5, z + 1))
    b.add("2x2x2", (cx + 5, cy - 5, z + 1), material="metal")
    b.add("2x2x2", (cx - 5, cy + 5, z + 1), material="metal")
    b.add("PowerTransmissionDevice", (cx, cy, z + 0.5))
    for dx, dy in ((4, 0), (-4, 0), (0, 4), (0, -4)):
        b.add("CoinHold", (cx + dx, cy + dy, z + 0.5))
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        b.add("TechnologyHold", (cx + dx, cy + dy, z + 0.5))


def add_keep(b: BaseBuilder, cx: float, cy: float, z0: float, courses: int) -> dict:
    """16 x 16 m armored keep: ``courses`` 6 m rings, interior floors, roof pavilion and core.

    The BaseCore sits in the top armored room, one metre beneath the solid 16 x 16
    roof slab and the 2 x 2 x 4 m stone/glass lantern cap that crowns the keep.
    A vertical trace from 50 m above the core therefore always hits a non-core
    base module (the lantern cap first), and the core is enclosed by 2 m armor
    walls on all four sides.
    """
    for i in range(courses):
        z = z0 + 6 * i
        b.add("Armor2x6x16", (cx, cy - 7, z + 3))
        b.add("Armor2x6x16", (cx, cy + 7, z + 3))
        b.add("Armor12x6x2", (cx - 7, cy, z + 3))
        b.add("Armor12x6x2", (cx + 7, cy, z + 3))
        if i < courses - 1:
            b.slab(cx - 6, cx + 6, cy - 6, cy + 6, z + 6)
    roof_z = z0 + 6 * courses
    # Top room floor at roof_z-2..roof_z-1 and the solid roof at roof_z..roof_z+1.
    b.slab(cx - 6, cx + 6, cy - 6, cy + 6, roof_z - 1)
    b.slab(cx - 8, cx + 8, cy - 8, cy + 8, roof_z + 1)
    roof_top = roof_z + 1
    # Crown pavilion: four 8 m spires, crenellated stone merlons and a stone + glass lantern cap.
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add("Structure_2x8x2", (cx + 7 * sx, cy + 7 * sy, roof_top + 4))
    for sx in (-1, 1):
        for dy in (-4, 0, 4):
            b.add("2x2x2", (cx + 7 * sx, cy + dy, roof_top + 1), material="stone")
    for sy in (-1, 1):
        for dx in (-4, 0, 4):
            b.add("2x2x2", (cx + dx, cy + 7 * sy, roof_top + 1), material="stone")
    b.add("2x2x2", (cx, cy, roof_top + 1), material="stone")
    b.add("2x2x2", (cx, cy, roof_top + 3), material="glass")
    # BaseCore in the armored top room, directly below the roof slab and lantern cap.
    core_z = roof_z - 0.5
    b.d.core((cx, cy, core_z))
    return {"roof_top": roof_top, "top": roof_top + 8, "core_z": core_z, "cover_z": roof_top + 4}


def add_tower(b: BaseBuilder, cx: float, cy: float, courses: int = 6) -> None:
    """16 x 16 m hollow bastion tower: armor rings, a stone gallery, floors and a top battery."""
    for i in range(courses):
        z = 6 * i
        b.add("Armor2x6x16", (cx, cy - 7, z + 3))
        b.add("Armor2x6x16", (cx, cy + 7, z + 3))
        b.add("Armor12x6x2", (cx - 7, cy, z + 3))
        b.add("Armor12x6x2", (cx + 7, cy, z + 3))
        if i in (1, 3):
            b.slab(cx - 6, cx + 6, cy - 6, cy + 6, z + 6)
    # Stone machicolation gallery at 24..26 m: 18 two-metre blocks projecting 2 m from the tower faces.
    for sx in (-1, 1):
        for yc in (cy - 6, cy - 2, cy + 2, cy + 6):
            b.add("2x2x2", (cx + sx * 9, yc, 25), material="stone")
    for sy in (-1, 1):
        for xc in (cx - 8, cx - 4, cx, cx + 4, cx + 8):
            b.add("2x2x2", (xc, cy + sy * 9, 25), material="stone")
    add_battery(b, cx, cy, 6 * courses + 1, base_slab=True)


def add_roof_lift(b: BaseBuilder, cx: float, cy: float, cz: float, width: int, height: int, depth: int) -> None:
    """Roof-entry lift bay on a 6 m launch cradle.

    The validator treats a roof approach as a square shaft column of half-width
    width/2+2 and z from hangar centre-10.5 upward. The hangar depth is chosen as
    width+8 so the two 2 m cradle walls sit exactly outside that column
    (|x-cx| in [width/2+3, width/2+4]); nothing else is placed in the column.
    """
    assert depth == width + 8 and height >= 14
    hangar_bottom = cz - height / 2.0
    cradle_z0 = hangar_bottom - 6.0
    off = depth // 2 - 1  # 16 for a 34 m deep bay
    for sx in (-1, 1):
        for yc in (cy - 12, cy, cy + 12):
            b.add("Armor12x6x2", (cx + sx * off, yc, cradle_z0 + 3.0))
        # Glass beacons on the outer cradle corners (kept 1 m clear of the shaft in Y).
        for sy in (-1, 1):
            b.add("2x2x2", (cx + sx * off, cy + sy * 17, hangar_bottom + 1.0), material="glass")


def add_bridge(b: BaseBuilder, x0: float, x1: float, y0: float, y1: float, z_bottom: float = 8.0) -> None:
    """4 m wide gantry bridge at ``z_bottom``..``z_bottom+1`` on one 2x2x8 pier."""
    x0, x1 = min(x0, x1), max(x0, x1)
    y0, y1 = min(y0, y1), max(y0, y1)
    b.slab(x0, x1, y0, y1, z_bottom + 1.0)
    b.add("Structure_2x8x2", ((x0 + x1) * 0.5, (y0 + y1) * 0.5, z_bottom * 0.5))


# ---------------------------------------------------------------------------
# Harbor - 2 front-entry heavy bays
# ---------------------------------------------------------------------------


def build_harbor() -> dd.Design:
    b = BaseBuilder("Harbor", "Harbor")
    d = b.d

    # Bay order: two heavy front-entry bays on the +X edge (door plane x=+64).
    d.hangar((44, -16, 9), width=32, height=18, depth=40, block_id="harbor-bay-1")
    d.hangar((44, 16, 9), width=32, height=18, depth=40, block_id="harbor-bay-2")

    # Stepped ward: three armor terraces with 1 m structure decks (floors 7 / 14 / 21).
    b.armor_rect(-56, 24, -48, 48, 0)
    b.slab(-56, 24, -48, 48, 7)          # T1 80 x 96, floor 7
    b.armor_rect(-48, 0, -32, 32, 7)
    b.slab(-48, 0, -32, 32, 14)          # T2 48 x 64, floor 14
    b.armor_rect(-32, 0, -16, 16, 14)
    b.slab(-32, 0, -16, 16, 21)          # T3 32 x 32, floor 21

    # Central keep (16 x 16) from T3, three 6 m courses + crown pavilion (top 48 m).
    add_keep(b, -16, 0, 21, 3)

    # Twin 16 x 16 bastion towers flanking the hangars, 6 armor courses + top battery (top 41 m).
    add_tower(b, 44, -40, 6)
    add_tower(b, 44, 40, 6)

    # Twelve batteries: six along the T1 side ramparts (outer edge), four on the T2 side
    # edges and one on each tower top. Every deck's outer edge faces open air, so its
    # outer half has clear line of sight to the attacker ring; higher tiers sit inward.
    for cx in (-48, -16, 16):            # T1 side-edge batteries, outer edge y=+/-48
        for cy in (-40, 40):
            add_battery(b, cx, cy, 7)
    for cx in (-40, -8):                 # T2 side-edge batteries, outer edge y=+/-32
        for cy in (-24, 24):
            add_battery(b, cx, cy, 14)

    # Treasury pad on the T2 rear shoulder between the two rear batteries.
    add_vault(b, -40, 0, 14)

    # T1 ramparts: rear wall and side-wall stretches between the batteries (6 m armor + stone merlons).
    b.armor_rect(-56, -54, -32, 32, 7)
    b.merlons_x(-55, (-28, -20, -12, -4, 4, 12, 20, 28), 13)
    for sy in (-1, 1):
        y_lo, y_hi = (46, 48) if sy > 0 else (-48, -46)
        b.armor_rect(-40, -24, y_lo, y_hi, 7)
        b.armor_rect(-8, 8, y_lo, y_hi, 7)
        b.merlons_y(47 * sy, (-36, -28, -4, 4), 13)

    # Crenellated parapets on the T2 side edges and the T3 balcony around the keep.
    for sy in (-1, 1):
        b.merlons_y(31 * sy, (-30, -26, -22, -18), 14)
    b.merlons_x(-47, (-14, -10, 10, 14), 14)   # vault occupies the -8..8 centre of the T2 rear edge
    for sy in (-1, 1):
        b.merlons_y(15 * sy, (-31, -27, -7, -3), 21)
    b.merlons_x(-31, (-12, -8, -4, 0, 4, 8, 12), 21)
    b.merlons_x(-1, (-12, -8, -4, 0, 4, 8, 12), 21)

    # T2 gatehouse on the centre line: stone piers, timber gate with a glass transom, stone lintel.
    for y in (-5, 5):
        for zc in (8, 10, 12):
            b.add("2x2x2", (1, y, zc), material="stone")
    for yc in (-3, -1, 1, 3):
        b.add("2x2x2", (1, yc, 8), material="wood")
        b.add("2x2x2", (1, yc, 10), material="wood")
        b.add("2x2x2", (1, yc, 12), material="glass")
        b.add("2x2x2", (1, yc, 14), material="stone")
    # Beacon piers along the T2 face: metal base + glass lantern.
    for y in (-28, -20, -12, 12, 20, 28):
        b.add("2x2x2", (1, y, 8), material="metal")
        b.add("2x2x2", (1, y, 10), material="glass")

    # Beacon avenue between the gatehouse and the hangar backs: four stone/glass lamp posts.
    for x in (8, 16):
        for sy in (-1, 1):
            b.add("2x2x2", (x, 6 * sy, 8), material="metal")
            b.add("2x2x2", (x, 6 * sy, 10), material="glass")

    # Gantry bridges from the T1 front batteries into the bastion towers (8 m deck).
    for sy in (-1, 1):
        add_bridge(b, 24, 36, 38 * sy, 42 * sy, 8)

    return d


# ---------------------------------------------------------------------------
# Citadel - 2 front heavy bays + 2 roof-entry lift bays
# ---------------------------------------------------------------------------


def build_citadel() -> dd.Design:
    b = BaseBuilder("Citadel", "Citadel")
    d = b.d

    # Bay order: two heavy front-entry bays first (slots 0-1), then two roof lift bays (slots 2-3).
    d.hangar((48, -18, 9), width=32, height=18, depth=40, block_id="citadel-bay-1")
    d.hangar((48, 18, 9), width=32, height=18, depth=40, block_id="citadel-bay-2")
    d.hangar((-51, -34, 20), width=26, height=14, depth=34, roof=True, block_id="citadel-bay-3")
    d.hangar((-51, 34, 20), width=26, height=14, depth=34, roof=True, block_id="citadel-bay-4")

    # Ward tiers.
    b.armor_rect(-68, 28, -52, 52, 0)
    b.slab(-68, 28, -52, 52, 7)          # T1 96 x 104, floor 7
    b.armor_rect(-32, 16, -32, 32, 7)
    b.slab(-32, 16, -32, 32, 14)         # T2 48 x 64, floor 14
    b.armor_rect(-24, 8, -16, 16, 14)
    b.slab(-24, 8, -16, 16, 21)          # T3 32 x 32, floor 21

    # Roof lift cradles on the T1 rear shoulder, clear of the keep and T2.
    add_roof_lift(b, -51, -34, 20, 26, 14, 34)
    add_roof_lift(b, -51, 34, 20, 26, 14, 34)

    # Central keep: 4 armor courses + crown pavilion (top 54 m).
    add_keep(b, -16, 0, 21, 4)

    # Twin front bastion towers.
    add_tower(b, 46, -44, 6)
    add_tower(b, 46, 44, 6)

    # Twelve batteries: 6 on T1, 4 on T2, 2 on the towers.
    for cy in (-8, 8):                   # T1 rear shoulder batteries
        add_battery(b, -60, cy, 7)
    for cy in (-44, 44):                 # T1 side batteries, flush with the base edge
        add_battery(b, -16, cy, 7)
        add_battery(b, 0, cy, 7)
    for cy in (-24, 24):                 # T2 side batteries
        add_battery(b, -24, cy, 14)
        add_battery(b, 0, cy, 14)

    # Treasury pad on T3 in front of the keep.
    add_vault(b, 0, 0, 21)

    # T1 gate rampart wall with an 8 m central gap, plus short side ramparts at the front corners.
    b.armor_rect(24, 26, -32, -4, 7)
    b.armor_rect(24, 26, 4, 32, 7)
    b.merlons_x(25, (-28, -20, -12, 12, 20, 28), 13)
    # Timber and glass gate filling the 8 m rampart gap (y -4..4, z 7..13).
    for yc in (-3, -1, 1, 3):
        b.add("2x2x2", (25, yc, 8), material="wood")
        b.add("2x2x2", (25, yc, 10), material="wood")
        b.add("2x2x2", (25, yc, 12), material="glass")
    b.armor_rect(12, 28, 50, 52, 7)
    b.armor_rect(12, 28, -52, -50, 7)
    b.merlons_y(51, (16, 24), 13)
    b.merlons_y(-51, (16, 24), 13)

    # Crenellated parapets: T1 side edge under the lift bays, T2 side/rear edges, T3 balcony.
    for sy in (-1, 1):
        b.merlons_y(51 * sy, (-64, -58, -52, -46, -40, -32, -28), 7)
        b.merlons_y(31 * sy, (-14, -10, 10, 14), 14)
    b.merlons_x(-31, (-14, -10, -6, -2, 2, 6, 10, 14), 14)
    for sy in (-1, 1):
        b.merlons_y(15 * sy, (-22, -18, -14, -10, -6, -2, 2, 6), 21)
    b.merlons_x(7, (-12, -4, 0, 4, 12), 21)    # keep clear of the vault's (7, +/-7) corner pillars
    b.merlons_x(-23, (-12, 12), 21)

    # Buttresses on the T2 front face (8 m stone pilasters).
    for y in (-28, -20, -12, 12, 20, 28):
        b.add("Structure_2x8x2", (17, y, 11))
    # Beacon pylons on the T1 front corners.
    for sy in (-1, 1):
        b.add("2x2x2", (26, 38 * sy, 8), material="metal")
        b.add("2x2x2", (26, 38 * sy, 10), material="glass")

    # Gantry bridges from the T1 side batteries to the front towers.
    for sy in (-1, 1):
        add_bridge(b, 28, 38, 42 * sy, 46 * sy, 8)

    return d


# ---------------------------------------------------------------------------
# Crown - 4 front-entry bays + 2 roof-entry lift bays
# ---------------------------------------------------------------------------


def build_crown() -> dd.Design:
    b = BaseBuilder("Crown", "Crown")
    d = b.d

    # Bay order: four front-entry bays first (slots 0-3), then two roof lift bays (slots 4-5).
    d.hangar((64, -18, 9), width=32, height=18, depth=40, block_id="crown-bay-1")
    d.hangar((64, 18, 9), width=32, height=18, depth=40, block_id="crown-bay-2")
    d.hangar((30, -46, 8), width=28, height=16, depth=36, yaw=-90, block_id="crown-bay-3")
    d.hangar((30, 46, 8), width=28, height=16, depth=36, yaw=90, block_id="crown-bay-4")
    d.hangar((-64, -38, 20), width=26, height=14, depth=34, roof=True, block_id="crown-bay-5")
    d.hangar((-64, 38, 20), width=26, height=14, depth=34, roof=True, block_id="crown-bay-6")

    # Ward tiers.
    b.armor_rect(-84, 12, -64, 64, 0)
    b.slab(-84, 12, -64, 64, 7)          # T1 96 x 128, floor 7
    b.armor_rect(-44, 12, -32, 32, 7)
    b.slab(-44, 12, -32, 32, 14)         # T2 56 x 64, floor 14
    b.armor_rect(-40, 8, -16, 16, 14)
    b.slab(-40, 8, -16, 16, 21)          # T3 48 x 32, floor 21

    # Roof lift cradles on the T1 rear shoulder.
    add_roof_lift(b, -64, -38, 20, 26, 14, 34)
    add_roof_lift(b, -64, 38, 20, 26, 14, 34)

    # Central keep: 5 armor courses + crown pavilion (top 60 m).
    add_keep(b, -24, 0, 21, 5)

    # Twin front corner towers between the heavy and flank bays.
    add_tower(b, 52, -42, 6)
    add_tower(b, 52, 42, 6)

    # Twelve batteries: 6 on T1, 4 on T2, 2 on the towers.
    for cy in (-8, 8):                   # T1 rear shoulder batteries
        add_battery(b, -64, cy, 7)
    for cy in (-56, 56):                 # T1 side batteries, flush with the base edge
        add_battery(b, -36, cy, 7)
        add_battery(b, -4, cy, 7)
    for cy in (-24, 24):                 # T2 side batteries
        add_battery(b, -36, cy, 14)
        add_battery(b, -4, cy, 14)

    # Treasury pad on T3 east of the keep.
    add_vault(b, -4, 0, 21)

    # Side ramparts on the T1 edge (6 m armor + stone merlons); the rear edge stays open so
    # the two rear batteries have clear outward fire over the T1 deck to the -X ring.
    for sy in (-1, 1):
        y_lo, y_hi = (62, 64) if sy > 0 else (-64, -62)
        b.armor_rect(-80, -48, y_lo, y_hi, 7)
        b.armor_rect(-28, -12, y_lo, y_hi, 7)
        b.merlons_y(63 * sy, (-76, -68, -60, -52, -24, -16), 13)
    # Low crenellated parapets: rear edge behind the two rear batteries, side-edge gap, T2 and T3 edges.
    b.merlons_x(-83, (-12, -8, -4, 0, 4, 8, 12), 7)
    for sy in (-1, 1):
        b.merlons_y(63 * sy, (6, 10), 7)
        b.merlons_y(31 * sy, (-26, -22, -18, -14, 6, 10), 14)
    b.merlons_x(-43, (-14, -10, -6, -2, 2, 6, 10, 14), 14)
    for sy in (-1, 1):
        b.merlons_y(15 * sy, (-37, -31, -25, -19, -13, -7, -1, 5), 21)
    b.merlons_x(-39, (-12, -8, -4, 0, 4, 8, 12), 21)
    b.merlons_x(7, (-12, -8, -4, 0, 4, 8, 12), 21)

    # Forecourt: a 1 m paved apron between the T1/T2 wall and the heavy bays, with six 16 m
    # buttresses against the wall and twin beacon piers flanking the central approach.
    b.slab(12, 44, -26, 26, 1)
    for y in (-24, -16, -8, 8, 16, 24):
        b.add("Structure_2x8x2", (13, y, 5))
        b.add("Structure_2x8x2", (13, y, 13))
    # Timber-and-glass portal set into the T1/T2 wall base on the central forecourt axis.
    for yc in (-3, -1, 1, 3):
        b.add("2x2x2", (13, yc, 2), material="wood")
        b.add("2x2x2", (13, yc, 4), material="wood")
        b.add("2x2x2", (13, yc, 6), material="glass")
    for sy in (-1, 1):
        for zc, mat in ((2, "metal"), (4, "glass"), (6, "metal"), (8, "glass")):
            b.add("2x2x2", (16, 11 * sy, zc), material=mat)

    return d


# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------

BUILDERS = {
    "Harbor": build_harbor,
    "Citadel": build_citadel,
    "Crown": build_crown,
}


def build_all(write: bool = True, out_dir: str | None = None) -> list[str]:
    paths = []
    for name, fn in BUILDERS.items():
        design = fn()
        path = os.path.join(out_dir or BASE_DIR, f"{name}.json")
        if write:
            design.write(path)
        paths.append(path)
    return paths


if __name__ == "__main__":
    import argparse

    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="write to LocalArtifacts/v4-work/bases/check and validate")
    args = ap.parse_args()
    out_dir = os.path.join(dd.ROOT, "LocalArtifacts", "v4-work", "bases", "check") if args.check else None
    out = build_all(write=True, out_dir=out_dir)
    dd.report_designs(out, verbose=True)
