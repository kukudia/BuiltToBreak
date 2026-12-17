"""Reproducible generator for the six bundled Building example designs (V4).

Run with the bundled Python (never PATH python):

    C:\\Users\\12046\\.dsh\\dsh-runtimes\\dsh-primary-runtime\\dependencies\\python\\python.exe \\
        Tools/Design/demo_buildings.py [building names...]

The generator imports the shared `demo_design` toolkit, rebuilds every layout
from code, preserves the embedded outpost garrison blueprints verbatim from
the original snapshots in `LocalArtifacts/v4-work/buildings/before/`, validates
the power network / overlap / floor rules, and writes the six JSON files under
`Content/Demo/Buildings/`.

Authoring coordinates follow demo_design: x = depth (UE X), y = width (UE Y),
z = height (UE Z), all in metres.  `Build.add()` takes the *bottom* z of a
module so every object rests on the surface below it.

Design notes live in Tools/Design/Buildings-Design.md.
"""
from __future__ import annotations

import copy
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import demo_design as dd  # noqa: E402

ROOT = dd.ROOT
BUILDINGS_DIR = os.path.join(ROOT, "Content", "Demo", "Buildings")
ARTIFACT_DIR = os.path.join(ROOT, "LocalArtifacts", "v4-work", "buildings")
SNAPSHOT_PATH = os.path.join(ARTIFACT_DIR, "before", "original_buildings.json")

# ---------------------------------------------------------------------------
# Requirements checked on every generated building (see task-5).
# ---------------------------------------------------------------------------

MIN_TURRETS = 48
MIN_REPAIR = 42
MIN_COLLECTION = 42
MIN_GENERATORS = 6
MIN_HOLDS = 1
HEIGHT_RANGE = (26.0, 44.0)
BOUND_LIMIT = 30.0          # |x| and |y| in metres
FOUNDATION_RADIUS = 45.0    # half diagonal of the JSON foundation footprint
MAX_FILE_BYTES = 4 * 1024 * 1024
# V5: every large Armor*/Structure_* plate is now tiled with 1-2 m definition bricks, so the
# runtime module estimate grows (dry dock ~2.5k, sky relay ~3.3k); the 900 minimum is kept.
MODULE_RANGE = (900, 4000)  # runtime module estimate guidance (V5 small-part rule)

# Garrison buildings keep the original guard snapshot and get a clear pad.
GARRISON = {
    "North Watch": {"guard": "Finch", "parts": 95},
    "Split Gate": {"guard": "Pike", "parts": 120},
    "Storm Spire": {"guard": "Manta", "parts": 116},
}

# Original embedded outposts, loaded once so re-runs stay byte-identical.
_ORIGINALS: dict | None = None


# ---------------------------------------------------------------------------
# Authoring helper
# ---------------------------------------------------------------------------

class Build:
    """Thin safety wrapper around demo_design.Design.

    Tracks tags for diagnostics and rejects overlapping modules immediately so
    layout mistakes point at the module that caused them.
    """

    CELL = 4.0

    def __init__(self, name: str):
        self.name = name
        self.design = dd.Design(name, "building")
        self.tags: list[str] = []
        self._boxes: list[tuple[tuple[float, float, float], tuple[float, float, float]]] = []
        self._grid: dict[tuple[int, int, int], list[int]] = {}
        self.pad: dict | None = None
        self.deploy: tuple[float, float, float] | None = None
        self.yaw: int = 0

    # -- geometry ----------------------------------------------------------
    @staticmethod
    def extent(part: str, yaw: int = 0) -> tuple[float, float, float]:
        dx, dy, dz = dd.PARTS[part].dims
        if int(round(yaw)) % 180 == 90:
            dx, dy = dy, dx
        return dx, dy, dz

    def _cells(self, lo, hi):
        c = self.CELL
        out = []
        for ix in range(int(math.floor(lo[0] / c)), int(math.floor((hi[0] - 1e-6) / c)) + 1):
            for iy in range(int(math.floor(lo[1] / c)), int(math.floor((hi[1] - 1e-6) / c)) + 1):
                for iz in range(int(math.floor(lo[2] / c)), int(math.floor((hi[2] - 1e-6) / c)) + 1):
                    out.append((ix, iy, iz))
        return out

    def add(self, part: str, x: float, y: float, z: float, *, yaw: int = 0,
            material: str = "", tag: str = "", cargo: list | None = None):
        """Place a module by its horizontal centre (x, y) and bottom height z."""
        p = dd.PARTS[part]
        if material and not p.supports_material:
            raise ValueError(f"{self.name}: {part} does not support material '{material}'")
        if z < -1e-6:
            raise ValueError(f"{self.name}: {part} at ({x}, {y}) starts below the floor: z={z}")
        if yaw % 90:
            raise ValueError(f"{self.name}: only 90-degree yaw multiples are allowed (got {yaw})")
        # Quantise the rotation the same way the JSON writer does so the
        # in-memory bounds (and foundation) match what later readers compute.
        rot = tuple(round(v, 8) for v in dd.q_yaw(yaw)) if yaw else None
        start = len(self.design.blocks)
        b = self.design.add(part, (x, y, z + p.dims[2] / 2.0), rot=rot, material=material, cargo=cargo)
        label = tag or part
        # Large canonical parts are expanded into the 1-2 m definition bricks by Design.add;
        # register every generated brick in the overlap/tag index.
        for block in self.design.blocks[start:]:
            lo, hi = block.aabb()
            for index in self._cells(lo, hi):
                for other in self._grid.get(index, ()):
                    olo, ohi = self._boxes[other]
                    if all(min(hi[k], ohi[k]) - max(lo[k], olo[k]) > 0.02 for k in range(3)):
                        raise ValueError(
                            f"{self.name}: overlap {label} {part}@({x:g},{y:g},{z:g}) "
                            f"[{lo[0]:.2f},{hi[0]:.2f}]x[{lo[1]:.2f},{hi[1]:.2f}]x[{lo[2]:.2f},{hi[2]:.2f}] "
                            f"with {self.tags[other]} "
                            f"[{olo[0]:.2f},{ohi[0]:.2f}]x[{olo[1]:.2f},{ohi[1]:.2f}]x[{olo[2]:.2f},{ohi[2]:.2f}]")
            idx = len(self._boxes)
            self._boxes.append((lo, hi))
            self.tags.append(label)
            for cell in self._cells(lo, hi):
                self._grid.setdefault(cell, []).append(idx)
        return b

    def fill(self, part: str, x0: float, x1: float, y0: float, y1: float, z0: float, z1: float, *,
             yaw: int = 0, material: str = "", tag: str = "") -> int:
        """Tile a rectangular region [x0,x1) x [y0,y1) x [z0,z1) with grid-aligned modules."""
        dx, dy, dz = self.extent(part, yaw)
        for name, a0, a1, d in (("x", x0, x1, dx), ("y", y0, y1, dy), ("z", z0, z1, dz)):
            count = (a1 - a0) / d
            if abs(count - round(count)) > 1e-6:
                raise ValueError(f"{self.name}: {part} fill region not aligned on {name}: "
                                 f"{a0}..{a1} with cell {d}")
        nx, ny, nz = (int(round((x1 - x0) / dx)), int(round((y1 - y0) / dy)), int(round((z1 - z0) / dz)))
        for i in range(nx):
            for j in range(ny):
                for k in range(nz):
                    self.add(part, x0 + dx * (i + 0.5), y0 + dy * (j + 0.5), z0 + dz * k,
                             yaw=yaw, material=material, tag=tag)
        return nx * ny * nz

    def check_clear(self, x0, x1, y0, y1, z0, z1, label="pad"):
        """Raise if any module intersects the open volume (touching is allowed)."""
        for (blo, bhi), tag in zip(self._boxes, self.tags):
            if all(min(x1, bhi[0]) - max(x0, blo[0]) > 0.02 for _ in (0,)) and \
               min(y1, bhi[1]) - max(y0, blo[1]) > 0.02 and \
               min(z1, bhi[2]) - max(z0, blo[2]) > 0.02:
                raise ValueError(f"{self.name}: {label} volume blocked by {tag} "
                                 f"[{blo[0]:.2f},{bhi[0]:.2f}]x[{blo[1]:.2f},{bhi[1]:.2f}]x[{blo[2]:.2f},{bhi[2]:.2f}]")

    # -- convenience shorthands -------------------------------------------
    def turret(self, x, y, z, tag="turret"):
        return self.add("Turret", x, y, z, tag=tag)

    def relay(self, x, y, z, tag="relay"):
        return self.add("PowerTransmissionDevice", x, y, z, tag=tag)

    def gen(self, x, y, z, tag="generator"):
        return self.add("PowerGeneratingUnit", x, y, z, tag=tag)


# ---------------------------------------------------------------------------
# Power-network report (mirrors demo_design._validate_power, but names tags)
# ---------------------------------------------------------------------------

def power_report(b: Build) -> list[str]:
    """Return human-readable power issues; empty means every load is fully supplied."""
    issues: list[str] = []
    nodes = []
    for i, blk in enumerate(b.design.blocks):
        p = dd.PARTS[blk.part]
        if p.power == "none":
            continue
        nodes.append({"idx": i, "role": p.power, "pos": blk.pos, "output": p.output,
                      "range": p.power_range, "conn": p.connection_range,
                      "min": p.min_work, "std": p.standard_work, "tag": b.tags[i]})
    gens = [n for n in nodes if n["role"] == "generator"]
    relays = [n for n in nodes if n["role"] == "relay"]
    loads = [n for n in nodes if n["role"] == "load"]

    def within(a, c, r):
        return all(abs(a[k] - c[k]) * 100.0 <= r + 1e-6 for k in range(3))

    if not gens:
        issues.append("no generator")
    comp_gen: set[int] = set()
    comps = []
    visited = [False] * len(relays)
    for ri in range(len(relays)):
        if visited[ri]:
            continue
        stack = [ri]
        visited[ri] = True
        rset: set[int] = set()
        gset: set[int] = set()
        while stack:
            cur = stack.pop()
            rset.add(cur)
            for gi, g in enumerate(gens):
                if within(relays[cur]["pos"], g["pos"], relays[cur]["conn"]) and gi not in gset:
                    gset.add(gi)
                    for rj in range(len(relays)):
                        if not visited[rj] and within(g["pos"], relays[rj]["pos"], relays[rj]["conn"]):
                            visited[rj] = True
                            stack.append(rj)
            for rj in range(len(relays)):
                if not visited[rj] and within(relays[cur]["pos"], relays[rj]["pos"],
                                              min(relays[cur]["conn"], relays[rj]["conn"])):
                    visited[rj] = True
                    stack.append(rj)
        comps.append((rset, gset))
    powered = 0.0
    for rset, gset in comps:
        powered += sum(gens[g]["output"] for g in gset)
        comp_gen.update(gset)
    for gi, g in enumerate(gens):
        if gi not in comp_gen:
            issues.append(f"generator {g['tag']}@{tuple(round(v, 1) for v in g['pos'])} not connected")
    for load in loads:
        covered = [ci for ci, (rset, _) in enumerate(comps)
                   if any(within(load["pos"], relays[r]["pos"], relays[r]["range"]) for r in rset)]
        demand = max(load["min"], load["std"])
        if not covered:
            issues.append(f"load {load['tag']}@{tuple(round(v, 1) for v in load['pos'])} not covered")
            continue
        total = sum(sum(gens[g]["output"] for g in comps[ci][1]) for ci in covered)
        if total + 1e-6 < demand:
            issues.append(f"load {load['tag']}@{tuple(round(v, 1) for v in load['pos'])} "
                          f"has {total:.0f} < {demand:.0f}")
    total_demand = sum(max(l["min"], l["std"]) for l in loads)
    if powered + 1e-6 < total_demand:
        issues.append(f"powered output {powered:.0f} < total demand {total_demand:.0f}")
    return issues


def power_summary(b: Build) -> dict:
    roles = {"generator": 0, "relay": 0, "load": 0}
    demand = 0.0
    for blk in b.design.blocks:
        p = dd.PARTS[blk.part]
        if p.power != "none":
            roles[p.power] += 1
            if p.power == "load":
                demand += max(p.min_work, p.standard_work)
    return {"generators": roles["generator"], "relays": roles["relay"], "loads": roles["load"],
            "demand": demand, "supply": roles["generator"] * 4000.0}


# ---------------------------------------------------------------------------
# Outpost preservation
# ---------------------------------------------------------------------------

def _load_originals() -> dict:
    global _ORIGINALS
    if _ORIGINALS is not None:
        return _ORIGINALS
    originals: dict = {}
    snap = None
    if os.path.exists(SNAPSHOT_PATH):
        with open(SNAPSHOT_PATH, encoding="utf-8") as f:
            snap = json.load(f)
    for name, spec in GARRISON.items():
        source = None
        if snap and name in snap and snap[name].get("outpost"):
            source = snap[name]["outpost"]
        else:
            path = os.path.join(BUILDINGS_DIR, f"{name}.json")
            if os.path.exists(path):
                raw = dd.load_json(path)
                if raw.get("outpost"):
                    # First run against the original bundled files: freeze them.
                    if snap is None:
                        snap = {}
                    snap[name] = {"outpost": copy.deepcopy(raw["outpost"])}
                    source = raw["outpost"]
        if source is None:
            raise RuntimeError(f"no original outpost found for {name}")
        guards = source.get("garrison", [])
        if len(guards) != 1 or guards[0].get("name") != spec["guard"] or \
                len(guards[0].get("blueprint", {}).get("blocks", [])) != spec["parts"]:
            raise RuntimeError(f"{name}: unexpected original garrison "
                               f"({[g.get('name') for g in guards]}, parts="
                               f"{[len(g.get('blueprint', {}).get('blocks', [])) for g in guards]})")
        originals[name] = source
    if snap is not None and not os.path.exists(SNAPSHOT_PATH):
        os.makedirs(os.path.dirname(SNAPSHOT_PATH), exist_ok=True)
        with open(SNAPSHOT_PATH, "w", encoding="utf-8", newline="\n") as f:
            json.dump(snap, f, ensure_ascii=False, indent=1)
    _ORIGINALS = originals
    return originals


def _num(value: float):
    value = float(value)
    return int(value) if abs(value - round(value)) < 1e-9 else round(value, 3)


def apply_outpost(b: Build) -> dict:
    """Attach the preserved outpost, moving garrison deployment onto the clear pad."""
    originals = _load_originals()
    if b.name in GARRISON:
        if b.deploy is None or b.pad is None:
            raise RuntimeError(f"{b.name}: garrison building needs a pad and deploy point")
        outpost = copy.deepcopy(originals[b.name])
        dx, dy, dz = b.deploy
        for guard in outpost.get("garrison", []):
            # JSON position stores (x=UE Y, y=UE Z, z=UE X).
            guard["position"] = {"x": _num(dy), "y": _num(dz), "z": _num(dx)}
            guard["yaw"] = _num(b.yaw)
        outpost["enabled"] = True
        outpost["activationDistance"] = 45.0
        outpost.setdefault("garrison", [])
    else:
        outpost = {"enabled": False, "garrison": [], "activationDistance": 45.0}
    b.design.outpost = outpost
    return outpost


def guard_local_bounds(outpost: dict) -> tuple[tuple[float, float, float], tuple[float, float, float]]:
    """Authoring-space AABB (x, y, z) of the first garrison blueprint, relative to the deploy origin."""
    guard = outpost["garrison"][0]
    lo = [1e9, 1e9, 1e9]
    hi = [-1e9, -1e9, -1e9]
    for blk in guard["blueprint"]["blocks"]:
        # Base-design block: x = UE Y, y = UE Z, z = UE X; posX = UE Y, posY = UE Z, posZ = UE X.
        ue_y, ue_z, ue_x = blk["posX"], blk["posY"], blk["posZ"]
        sy, sz, sx = blk["x"], blk["y"], blk["z"]
        lo[0] = min(lo[0], ue_x - sx / 2.0); hi[0] = max(hi[0], ue_x + sx / 2.0)
        lo[1] = min(lo[1], ue_y - sy / 2.0); hi[1] = max(hi[1], ue_y + sy / 2.0)
        lo[2] = min(lo[2], ue_z - sz / 2.0); hi[2] = max(hi[2], ue_z + sz / 2.0)
    return tuple(lo), tuple(hi)


def check_pad(b: Build) -> list[str]:
    """Validate the garrison pad: open volume plus the guard blueprint fits inside it."""
    issues = []
    if b.name not in GARRISON:
        return issues
    if b.pad is None or b.deploy is None:
        return [f"{b.name}: missing pad/deploy"]
    pad = b.pad
    x0, x1, y0, y1, zmax = pad["x0"], pad["x1"], pad["y0"], pad["y1"], pad["zmax"]
    min_x = x1 - x0
    min_y = y1 - y0
    if min_x < 22.0 or min_y < 22.0 or zmax < 14.0:
        issues.append(f"{b.name}: pad {min_x:.0f}x{min_y:.0f}x{zmax:.0f} smaller than 22x22x14")
    try:
        b.check_clear(x0, x1, y0, y1, 0.0, zmax, label="garrison pad")
    except ValueError as exc:
        issues.append(str(exc))
    if issues:
        return issues
    outpost = _load_originals()[b.name]
    lo, hi = guard_local_bounds(outpost)
    dx, dy, dz = b.deploy
    bx0, bx1 = dx + lo[0], dx + hi[0]
    by0, by1 = dy + lo[1], dy + hi[1]
    bz0, bz1 = dz + lo[2], dz + hi[2]
    if bx0 < x0 or bx1 > x1 or by0 < y0 or by1 > y1 or bz0 < 0.0 or bz1 > zmax:
        issues.append(f"{b.name}: guard bounds [{bx0:.1f},{bx1:.1f}]x[{by0:.1f},{by1:.1f}]x"
                      f"[{bz0:.1f},{bz1:.1f}] outside pad {pad}")
    return issues


# ---------------------------------------------------------------------------
# Validation / reporting
# ---------------------------------------------------------------------------

def validate_build(b: Build) -> tuple[list[str], dict]:
    d = b.design
    m = d.metrics()
    issues: list[str] = []
    issues.extend(d.validate())
    issues.extend(power_report(b))
    issues.extend(check_pad(b))

    if m["turrets"] < MIN_TURRETS:
        issues.append(f"turrets {m['turrets']} < {MIN_TURRETS}")
    if m["repair_bots"] < MIN_REPAIR:
        issues.append(f"repair bots {m['repair_bots']} < {MIN_REPAIR}")
    if m["collection_bots"] < MIN_COLLECTION:
        issues.append(f"collection bots {m['collection_bots']} < {MIN_COLLECTION}")
    if m["generators"] < MIN_GENERATORS:
        issues.append(f"generators {m['generators']} < {MIN_GENERATORS}")
    for hold in ("CargoHold", "CoinHold", "TechnologyHold"):
        if m["counts"].get(hold, 0) < MIN_HOLDS:
            issues.append(f"missing {hold}")
    if m["hangars"]:
        issues.append("building contains a hangar")
    for forbidden in ("Cockpit", "BaseCore"):
        if m["counts"].get(forbidden, 0):
            issues.append(f"building contains {forbidden}")
    lo, hi = m["bounds_m"]["x"], m["bounds_m"]["y"]
    if max(abs(lo[0]), abs(lo[1]), abs(hi[0]), abs(hi[1])) > BOUND_LIMIT:
        issues.append(f"horizontal bounds {lo}..{hi} exceed +-{BOUND_LIMIT:g} m")
    if not (HEIGHT_RANGE[0] <= m["height_m"] <= HEIGHT_RANGE[1]):
        issues.append(f"height {m['height_m']} m outside {HEIGHT_RANGE}")
    f = m["foundation"]
    radius = math.hypot(f["length"] / 2.0, f["width"] / 2.0)
    if radius > FOUNDATION_RADIUS + 0.01:
        issues.append(f"foundation radius {radius:.1f} m > {FOUNDATION_RADIUS:g} m")
    if not (MODULE_RANGE[0] <= m["runtime_modules_estimate"] <= MODULE_RANGE[1]):
        issues.append(f"module estimate {m['runtime_modules_estimate']} outside {MODULE_RANGE}")
    return issues, m


# ===========================================================================
# 1. Dry Dock - twin gantry shipyard over a drydock cradle and keel
# ===========================================================================

def build_dry_dock() -> Build:
    """Dry Dock: U-shaped stone quays around a slipway with a vessel on the keel.

    Silhouette: long 7 m quays with 13 m armoured ramparts, two 29 m gantry
    portals at the slipway ends linked by a 38 m overhead crane girder, and a
    rib-and-keel hull skeleton in the basin.  Defense sits on the rampart walk
    (z=13.5), the inner quay edge (z=7.5), the portal cross-beams (z=32.5) and
    the crane girder (z=38.5).  Service bays line the quays under a rampart
    lean-to canopy with one generator per bay.
    """
    b = Build("Dry Dock")
    # --- quays: 7 m tall stone/metal stone-banded piers, 10 m wide, 48 m long.
    for y0, y1 in ((-24, -14), (14, 24)):
        b.fill("2x2x2", -24, 24, y0, y1, 0, 2, material="stone", tag="quay stone")
        b.fill("2x2x2", -24, 24, y0, y1, 2, 4, material="metal", tag="quay metal")
        b.fill("2x2x2", -24, 24, y0, y1, 4, 6, material="stone", tag="quay stone")
    for y in (-19, 19):
        for x in (-20, -12, -4, 4, 12, 20):
            b.add("Structure_10x1x8", x, y, 6, tag="quay deck")
    # --- outer buttress piers (8 m tall) along the quay faces.
    for s in (-1, 1):
        for x in range(-22, 23, 4):
            for z, mat in ((0, "stone"), (2, "stone"), (4, "metal"), (6, "stone")):
                b.add("2x2x2", x, 25 * s, z, material=mat, tag="outer pier")
    # --- inner basin pilasters (6 m tall), leaving the slipway mouth open.
    for s in (-1, 1):
        for x in range(-18, 19, 4):
            for z in (0, 2, 4):
                b.add("2x2x2", x, 13 * s, z, material="stone", tag="basin pier")
    # --- caisson gate closing the -X mouth of the basin.
    b.add("Armor2x6x16", -23, 0, 0, yaw=90, tag="caisson gate")
    for y in (-13, -11, -9, 9, 11, 13):
        for z in (0, 2, 4, 6):
            b.add("2x2x2", -23, y, z, material="stone", tag="caisson jamb")
    # --- armoured rampart on the outer quay edge with turrets and relays.
    for s in (-1, 1):
        for x in (-16, 0, 16):
            b.add("Armor2x6x16", x, 23 * s, 7, tag="rampart")
        for x in (-21, -15, -9, -3, 3, 9, 15, 21):
            b.turret(x, 23 * s, 13, tag=f"rampart turret {s:+d}/{x}")
        for x in (-20, -12, -4, 4, 12, 20):
            b.relay(x, 23 * s, 13, tag=f"rampart relay {s:+d}/{x}")
        for x in (-18, -6, 6, 18):
            b.add("2x1x1", x, 23 * s, 13, material="stone", tag="rampart crenel")
    # --- inner quay edge: turrets, relay row and bollards.
    for s in (-1, 1):
        for x in range(-21, 20, 4):
            b.turret(x, 15 * s, 7, tag=f"quay turret {s:+d}/{x}")
        for x in (-20, -12, -4, 4, 12, 20):
            b.relay(x, 16 * s, 7, tag=f"quay relay {s:+d}/{x}")
        for x in (-19, -15, -11, -7, -3, 1, 5, 9, 13, 17):
            b.add("1x1x1", x, 14.5 * s, 7, material="metal", tag="bollard")
    # --- service bays along the quays: 3 per side (21 bots each side of each type).
    bay_kinds = {
        -1: ("RepairBotContianer", "RepairBotContianer", "CollectionBotContainer"),
        1: ("CollectionBotContainer", "CollectionBotContainer", "RepairBotContianer"),
    }
    for s in (-1, 1):
        y0 = 20 * s
        for x0, kind in zip((-15, -2, 11), bay_kinds[s]):
            for dx in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
                for dy in (-1.0, 1.0):
                    b.add(kind, x0 + dx, y0 + dy, 7, tag=f"bay {kind}")
            b.add("1x1x1", x0, y0, 7, material="metal", tag="bay power post")
            b.relay(x0, y0, 8, tag="bay relay")
            b.gen(x0 + 7, y0, 7, tag="bay generator")
            # Lean-to canopy against the rampart wall.
            for cx in (x0 - 4, x0 - 2, x0, x0 + 2, x0 + 4):
                b.add("Structure_4x1x2", cx, y0, 12, tag="bay canopy")
    # --- twin gantry portals at the slipway ends.
    for sx in (-1, 1):
        x0 = 22 * sx
        for sy in (-1, 1):
            y0 = 19 * sy
            for ix in (-1, 1):
                for iy in (-1, 1):
                    for z, mat in ((7, "stone"), (9, "stone"), (11, "metal")):
                        b.add("2x2x2", x0 + ix, y0 + iy, z, material=mat, tag="gantry base")
            b.add("Structure_2x8x2", x0, y0, 13, tag="gantry pillar")
            b.add("Structure_2x8x2", x0, y0, 21, tag="gantry pillar")
            # Relay riser bolted to the inner face of the pillar.
            ry = y0 - sy * 1.5
            for z in (13, 20, 27):
                b.relay(x0, ry, z, tag=f"gantry riser {sx:+d}/{sy:+d}")
        # Portal cross-beam at z=29..32.
        for y in (-16, -8, 0, 8, 16):
            b.add("Structure_8x3x1", x0, y, 29, tag="portal beam")
        for y in (-16, -8, 8, 16):
            b.turret(x0, y, 32, tag=f"portal turret {sx:+d}/{y}")
        for y in (-12, -4, 4, 12):
            b.relay(x0, y, 32, tag=f"portal relay {sx:+d}/{y}")
    # --- overhead crane girder spanning the portals (z=32..38) with trolley and hook.
    b.add("Armor2x6x16", -14, 0, 32, tag="crane girder")
    b.add("Armor2x6x16", 2, 0, 32, tag="crane girder")
    b.add("Armor12x6x2", 16, 0, 32, yaw=90, tag="crane girder")
    for x in (-16, -8, 8, 16):
        b.relay(x, 0, 38, tag=f"girder relay {x}")
    for x in (-20, -12, -4, 4, 12, 20):
        b.turret(x, 0, 38, tag=f"girder turret {x}")
    b.add("2x2x2", 0, 0, 38, material="metal", tag="crane trolley")
    b.add("1x1x1", 0, 0, 40, material="glass", tag="crane cab glass")
    for z in (31, 30, 29, 28):
        b.add("1x1x1", 0, 0, z, material="metal", tag="crane cable")
    b.add("2x1x1", 0, 0, 27, material="metal", tag="crane hook")
    # --- vessel under construction in the basin: keel, cradle, ribs, decks, bridge.
    for x in (-16, -8, 0, 8, 16):
        b.add("2x2x2", x, 0, 0, material="stone", tag="keel block")
        for y in (-5, 5):
            b.add("2x2x2", x, y, 0, material="stone", tag="cradle block")
    for x in range(-19, 20, 2):
        b.add("2x2x2", x, 0, 2, material="metal", tag="keel")
    for x in (-20, -16, -12, -8, -4, 0, 4, 8, 12, 16, 20):
        b.add("Structure_8x3x1", x, 0, 4, tag="hull rib")
    b.add("Structure_10x1x8", -16, 0, 7, tag="hull deck")
    b.add("Structure_10x1x8", 12, 0, 7, tag="hull deck")
    # Bridge / vault tower over the aft deck.
    b.add("2x2x2", 12, 0, 8, material="metal", tag="bridge base")
    b.add("2x2x2", 12, 0, 10, material="glass", tag="bridge glass")
    b.add("2x2x2", 12, 0, 12, material="metal", tag="bridge")
    b.add("2x2x2", 12, 0, 14, material="metal", tag="bridge")
    b.add("CargoHold", 12, 0, 16, tag="CargoHold")
    b.add("1x1x1", 11.5, -0.5, 18, material="metal", tag="vault post")
    b.add("CoinHold", 11.5, -0.5, 19, tag="CoinHold")
    b.add("TechnologyHold", 11.5, -0.5, 20, tag="TechnologyHold")
    b.add("1x1x1", 11.5, -0.5, 21, material="glass", tag="vault lantern")
    b.relay(12.5, 0.5, 18, tag="vault relay")
    # Conduit mast from the bridge up to the crane girder.
    for z in range(8, 21):
        b.add("1x1x1", 13.5, 0, z, material="metal", tag="conduit mast")
    b.relay(13.5, 0, 21, tag="mast relay")
    for z in range(22, 31):
        b.add("1x1x1", 13.5, 0, z, material="metal", tag="conduit mast")
    b.relay(13.5, 0, 31, tag="mast relay")
    # Small deck winch, planks and a prow winch.
    b.add("2x2x2", 9, 0, 8, material="metal", tag="deck winch")
    b.add("1x1x1", 9, 0, 10, material="glass", tag="winch lamp")
    for x, y in ((10, 3.5), (10, -3.5), (14, 3.5), (14, -3.5)):
        b.add("2x1x1", x, y, 8, material="wood", tag="deck plank")
    b.add("2x2x2", 23, 0, 0, material="stone", tag="prow winch base")
    b.add("2x2x2", 23, 0, 2, material="metal", tag="prow winch")
    b.add("2x1x1", 23, 0, 4, material="metal", tag="prow winch drum")
    return b


# ===========================================================================
# 2. North Watch - bastion keep inside a square curtain wall with four towers
# ===========================================================================

def build_north_watch() -> Build:
    """North Watch: square bastion fort with a central keep and four corner towers.

    Silhouette: 9 m curtain wall with crenellated walk, four 32 m corner towers
    stepping in to a 4x4 shaft, a 33 m stepped keep against the back wall and a
    17 m gatehouse projecting from the front wall.  The open parade ground
    (x 0..24, y -12..12) is the garrison pad for Finch.  Turrets sit on the
    wall walk (z=8.5), the four tower tops (z=31.5), the keep roof (z=32.5) and
    the gatehouse roof (z=16.5); bot bays line the two side courtyards with
    generators against the curtain wall.
    """
    b = Build("North Watch")
    b.pad = {"x0": 0.0, "x1": 24.0, "y0": -12.0, "y1": 12.0, "zmax": 14.0}
    b.deploy = (12.0, 0.0, 5.0)
    b.yaw = 0

    # --- curtain wall: 6 m armour + 2 m crenellated stone course.
    for s in (-1, 1):
        # Walls along X at y=+-25, between the corner towers (x -18..18).
        for x in (-8, 8):
            b.add("Armor2x6x16", x, 25 * s, 0, tag="curtain wall")
        for x in (-17, 17):
            for z in (0, 2, 4):
                b.add("2x2x2", x, 25 * s, z, material="stone" if z < 4 else "metal",
                      tag="wall end pier")
        for x in range(-17, 18, 2):
            b.add("2x2x2", x, 25 * s, 6, material="stone", tag="wall parapet course")
        for x in (-14, -10, -6, -2, 2, 6, 10, 14):
            b.turret(x, 25 * s, 8, tag=f"wall turret {s:+d}/{x}")
        for x in (-12, -4, 4, 12):
            b.relay(x, 25 * s, 8, tag=f"wall relay {s:+d}/{x}")
        for x in (-16, 0, 16):
            b.add("2x1x1", x, 25 * s, 8, material="stone", tag="wall merlon")
        # Back wall along Y at x=-25; the front wall (x=+25) is split by the gatehouse.
        if s == -1:
            for y in (-8, 8):
                b.add("Armor2x6x16", 25 * s, y, 0, yaw=90, tag="curtain wall")
            for y in (-17, 17):
                for z in (0, 2, 4):
                    b.add("2x2x2", 25 * s, y, z, material="stone" if z < 4 else "metal",
                          tag="wall end pier")
            for y in range(-17, 18, 2):
                b.add("2x2x2", 25 * s, y, 6, material="stone", tag="wall parapet course")
            for y in (-14, -10, -6, -2, 2, 6, 10, 14):
                b.turret(25 * s, y, 8, tag=f"back wall turret {y}")
            for y in (-12, -4, 4, 12):
                b.relay(25 * s, y, 8, tag=f"back wall relay {y}")
            for y in (-16, 0, 16):
                b.add("2x1x1", 25 * s, y, 8, material="stone", tag="wall merlon")
        else:
            # Front wall runs between the towers (y +-18) and the gatehouse (y +-6).
            for y in (-12, 12):
                b.add("Armor12x6x2", 25 * s, y, 0, tag="front wall")
            for y in list(range(-17, -6, 2)) + list(range(7, 18, 2)):
                b.add("2x2x2", 25 * s, y, 6, material="stone", tag="front wall parapet")
            for y in (-14, -10, 10, 14):
                b.turret(25 * s, y, 8, tag=f"front wall turret {y}")
            for y in (-12, 12):
                b.relay(25 * s, y, 8, tag=f"front wall relay {y}")
            for y in (-16, 16):
                b.add("2x1x1", 25 * s, y, 8, material="stone", tag="front wall merlon")

    # --- four corner towers: 8x8 stone bastion, deck at 13 m, 4x4 shaft to 31 m.
    tower_cells = [(-3, -3), (-3, -1), (-3, 1), (-3, 3),
                   (-1, -3), (-1, -1), (-1, 1), (-1, 3),
                   (1, -3), (1, -1), (1, 1), (1, 3),
                   (3, -3), (3, -1), (3, 1), (3, 3)]
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = 22 * sx, 22 * sy
            perimeter = [(ix, iy) for ix, iy in tower_cells if abs(ix) == 3 or abs(iy) == 3]
            for z, mat in ((0, "stone"), (2, "stone"), (4, "metal"),
                           (6, "stone"), (8, "metal"), (10, "stone")):
                for ix, iy in perimeter:
                    b.add("2x2x2", cx + ix, cy + iy, z, material=mat, tag="tower shell")
            b.add("Structure_8x1x8", cx, cy, 12, tag="tower deck")
            # Outer-side crenellation ring on the deck (7 blocks).
            ring = {(ix, sy * 3) for ix in (-3, -1, 1, 3)} | {(sx * 3, iy) for iy in (-3, -1, 1, 3)}
            for ix, iy in sorted(ring):
                b.add("2x2x2", cx + ix, cy + iy, 13, material="stone", tag="tower parapet")
            for ix in (-1, 1):
                for iy in (-1, 1):
                    b.add("Structure_2x8x2", cx + ix, cy + iy, 13, tag="tower shaft")
                    b.add("Structure_2x8x2", cx + ix, cy + iy, 21, tag="tower shaft")
                    b.add("2x2x2", cx + ix, cy + iy, 29, material="metal", tag="tower crown")
                    b.turret(cx + ix, cy + iy, 31, tag=f"tower turret {sx:+d}/{sy:+d}/{ix}/{iy}")
            # Relay riser on the corner of the shaft facing the courtyard.
            rx, ry = cx - sx * 2.5, cy - sy * 2.5
            for z in (13, 19, 26):
                b.relay(rx, ry, z, tag=f"tower riser {sx:+d}/{sy:+d}")

    # --- keep: three stepped tiers against the back wall.
    # Base tier: x -24..-8, y -8..8, z 0..11.
    b.add("Armor2x6x16", -23, 0, 0, yaw=90, tag="keep base wall")
    b.add("Armor2x6x16", -9, 0, 0, yaw=90, tag="keep base wall")
    for y in (-7, 7):
        b.add("Armor12x6x2", -16, y, 0, yaw=90, tag="keep base wall")
    for z, mat in ((6, "metal"), (8, "stone")):
        for y in range(-7, 8, 2):
            for x in (-23, -9):
                b.add("2x2x2", x, y, z, material=mat, tag="keep base course")
        for x in range(-21, -10, 2):
            for y in (-7, 7):
                b.add("2x2x2", x, y, z, material=mat, tag="keep base course")
    for x in (-20, -12):
        for y in (-4, 4):
            b.add("Structure_8x1x8", x, y, 10, tag="keep base deck")
    # Mid tier: x -22..-12, y -6..6, z 11..22.
    b.add("Armor12x6x2", -21, 0, 11, tag="keep mid wall")
    b.add("Armor12x6x2", -13, 0, 11, tag="keep mid wall")
    for y in (-5, 5):
        for z, mat in ((11, "stone"), (13, "metal"), (15, "stone")):
            for x in (-19, -17, -15):
                b.add("2x2x2", x, y, z, material=mat, tag="keep mid wall")
    for z, mat in ((17, "metal"), (19, "stone")):
        for y in range(-5, 6, 2):
            for x in (-21, -13):
                b.add("2x2x2", x, y, z, material=mat, tag="keep mid course")
        for x in range(-19, -14, 2):
            for y in (-5, 5):
                b.add("2x2x2", x, y, z, material=mat, tag="keep mid course")
    b.add("Structure_12x1x10", -17, 0, 21, tag="keep mid deck")
    # Upper tier: x -21..-13, y -4..4, z 22..32 (solid stepped crown).
    for z, mat in ((22, "metal"), (24, "stone"), (26, "metal"), (28, "stone"), (30, "metal")):
        for x in range(-20, -13, 2):
            for y in range(-3, 4, 2):
                b.add("2x2x2", x, y, z, material=mat, tag="keep crown")
    for x, y in ((-20, -3), (-20, 3), (-14, -3), (-14, 3)):
        b.turret(x, y, 32, tag=f"keep turret {x}/{y}")
    b.relay(-17, 0, 32, tag="keep roof relay")
    # Conduit mast on the keep front deck rising to the roof relay.
    for z in (11, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 24, 25, 26, 28, 29, 30, 31):
        b.add("1x1x1", -10, 0, z, material="metal", tag="keep conduit mast")
    for z in (12, 20, 27):
        b.relay(-10, 0, z, tag="keep mast relay")
    # Keep power annex in front of the keep (2 generators + climbable conduit).
    b.gen(-7, -3, 0, tag="keep generator")
    b.gen(-7, 3, 0, tag="keep generator")
    b.relay(-7, 0, 0, tag="keep ground relay")
    for z in (2, 5, 8):
        b.relay(-7.5, 0, z, tag="keep face relay")
    b.relay(-4, 10, 0, tag="keep link relay")
    b.relay(-4, -10, 0, tag="keep link relay")
    # Vault stack on the keep base deck beside the conduit mast.
    b.add("CargoHold", -11, 5, 11, tag="CargoHold")
    b.add("CoinHold", -11, 5, 13, tag="CoinHold")
    b.add("TechnologyHold", -11, 5, 14, tag="TechnologyHold")

    # --- gatehouse: 12 m wide, 4 m deep, projecting from the front wall.
    for s in (-1, 1):
        for yc in (3, 5):
            for xc in (25, 27):
                for z, mat in ((0, "stone"), (2, "stone"), (4, "metal")):
                    b.add("2x2x2", xc, yc * s, z, material=mat, tag="gatehouse pier")
    for z, mat in ((6, "stone"), (8, "metal"), (10, "stone"), (12, "metal"), (14, "stone")):
        for xc in (25, 27):
            for yc in (-5, -3, -1, 1, 3, 5):
                b.add("2x2x2", xc, yc, z, material=mat, tag="gatehouse body")
    for xc, yc in ((25, -4), (25, 4), (27, -4), (27, 4)):
        b.turret(xc, yc, 16, tag=f"gatehouse turret {xc}/{yc}")
    b.relay(26, 0, 16, tag="gatehouse roof relay")
    for yc in (-5, 5):
        b.add("1x1x1", 26, yc, 16, material="glass", tag="gatehouse lantern")
    for s in (-1, 1):
        for z in (4, 10, 15):
            b.relay(27, 6.5 * s, z, tag=f"gatehouse riser {s:+d}")

    # --- courtyard relay rows and service bays along both side walls.
    for s in (-1, 1):
        for x in (-20, -12, -4, 4, 12, 20):
            b.relay(x, 16 * s, 0, tag=f"courtyard relay {s:+d}/{x}")
        y0 = 20 * s
        kinds = ("RepairBotContianer", "RepairBotContianer") if s < 0 else \
                ("CollectionBotContainer", "CollectionBotContainer")
        for x0, kind in zip((-5, 9), kinds):
            for dx in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
                for dy in (-2.0, 0.0, 2.0):
                    b.add(kind, x0 + dx, y0 + dy, 0, tag=f"bay {kind}")
            b.relay(x0, y0 - s, 0, tag="bay relay")
            b.add("1x1x1", x0 - 5.5, y0, 0, material="metal", tag="bay tool rack")
            if x0 == 9:
                b.add("1x1x1", x0 + 5.5, y0, 0, material="metal", tag="bay tool rack")
        b.add("1x1x1", 1.5, y0, 0, material="metal", tag="bay tool rack")
        for x in (2, 15):
            b.gen(x, 22.5 * s, 0, tag="wall generator")
    return b


# ===========================================================================
# 3. Sky Relay - four stepped relay terraces, corner dishes and a 43 m mast
# ===========================================================================

def build_sky_relay() -> Build:
    """Sky Relay: a terraced signal citadel with corner dish masts and a tall mast.

    Silhouette: 48 m service plaza, then 32 m, 24 m, 16 m and 8 m square
    terraces stepping to a 2x2 mast carried to 43 m with a glass beacon.  Four
    14 m dish masts stand off the plaza; the terraces carry 60 turrets at five
    heights (1.5 m plaza bays, 8.5 m, 15.5 m, 22.5 m, 29.5 m) and the dish pads
    (10.5 m).  Service bays and generators occupy the two open plaza aprons.
    """
    b = Build("Sky Relay")
    # --- 48x48 service plaza.
    for x in (-20, -12, -4, 4, 12, 20):
        for y in (-20, -12, -4, 4, 12, 20):
            b.add("Structure_8x1x8", x, y, 0, tag="plaza deck")
    # --- T1: 32x32 armoured terrace (z 1..8).
    for s in (-1, 1):
        for x in (-8, 8):
            b.add("Armor2x6x16", x, 15 * s, 1, tag="T1 wall")
        b.add("Armor2x6x16", 15 * s, -6, 1, yaw=90, tag="T1 wall")
        b.add("Armor12x6x2", 15 * s, 8, 1, tag="T1 wall")
    for x in (-12, -4, 4, 12):
        for y in (-12, -4, 4, 12):
            b.add("Structure_8x1x8", x, y, 7, tag="T1 deck")
    # T1 perimeter defense + relay ring + railings + corner pylons.
    for s in (-1, 1):
        for x in (-9, -3, 3, 9):
            b.turret(x, 15 * s, 8, tag=f"T1 turret {s:+d}/{x}")
        for y in (-9, -3, 3, 9):
            b.turret(15 * s, y, 8, tag=f"T1 turret {s:+d}/{y}")
        for x in (-6, 0, 6):
            b.relay(x, 13.5 * s, 8, tag=f"T1 relay {s:+d}/{x}")
        for y in (-6, 0, 6):
            b.relay(13.5 * s, y, 8, tag=f"T1 relay {s:+d}/{y}")
    for x in (-9, -7, -5, -3, -1, 1, 3, 5, 7, 9):
        for s in (-1, 1):
            b.add("2x1x1", x, 16 * s, 8, yaw=90, material="metal", tag="T1 railing")
            b.add("2x1x1", 16 * s, x, 8, material="metal", tag="T1 railing")
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add("2x2x2", 14 * sx, 14 * sy, 8, material="stone", tag="T1 junction pylon")
            b.relay(14 * sx, 14 * sy, 10, tag=f"T1 corner relay {sx:+d}/{sy:+d}")
    # --- T2: 24x24 block-built terrace (z 8..15) with outer buttresses.
    for z, mat in ((8, "stone"), (10, "metal"), (12, "stone")):
        for x in range(-11, 12, 2):
            for y in (-11, 11):
                b.add("2x2x2", x, y, z, material=mat, tag="T2 wall")
        for y in range(-9, 10, 2):
            for x in (-11, 11):
                b.add("2x2x2", x, y, z, material=mat, tag="T2 wall")
    for x in (-8, 0, 8):
        for y in (-8, 0, 8):
            b.add("Structure_8x1x8", x, y, 14, tag="T2 deck")
    for s in (-1, 1):
        for x in (-9, -3, 3, 9):
            b.turret(x, 11 * s, 15, tag=f"T2 turret {s:+d}/{x}")
        for y in (-9, -3, 3, 9):
            b.turret(11 * s, y, 15, tag=f"T2 turret {s:+d}/{y}")
        for x in (-6, 0, 6):
            b.relay(x, 9.5 * s, 15, tag=f"T2 relay {s:+d}/{x}")
        for y in (-6, 0, 6):
            b.relay(9.5 * s, y, 15, tag=f"T2 relay {s:+d}/{y}")
    for s in (-1, 1):
        for y in (-9, -3, 3, 9):
            for z in (8, 10, 12):
                b.add("2x2x2", 13 * s, y, z, material="stone", tag="T2 buttress")
        for x in (-9, -3, 3, 9):
            for z in (8, 10, 12):
                b.add("2x2x2", x, 13 * s, z, material="stone", tag="T2 buttress")
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add("2x2x2", 11 * sx, 11 * sy, 15, material="stone", tag="T2 corner beacon")
            b.add("2x2x2", 11 * sx, 11 * sy, 17, material="metal", tag="T2 corner beacon")
            b.add("1x1x1", 11 * sx, 11 * sy, 19, material="glass", tag="T2 beacon lamp")
    # --- T3: 16x16 block-built terrace (z 15..22).
    for z, mat in ((15, "stone"), (17, "metal"), (19, "stone")):
        for x in range(-7, 8, 2):
            for y in (-7, 7):
                b.add("2x2x2", x, y, z, material=mat, tag="T3 wall")
        for y in range(-5, 6, 2):
            for x in (-7, 7):
                b.add("2x2x2", x, y, z, material=mat, tag="T3 wall")
    for x in (-4, 4):
        for y in (-4, 4):
            b.add("Structure_8x1x8", x, y, 21, tag="T3 deck")
    for s in (-1, 1):
        for x in (-3, 0, 3):
            b.turret(x, 6.5 * s, 22, tag=f"T3 turret {s:+d}/{x}")
        for y in (-3, 0, 3):
            b.turret(6.5 * s, y, 22, tag=f"T3 turret {s:+d}/{y}")
        for x in (-4, 0, 4):
            b.relay(x, 5.5 * s, 22, tag=f"T3 relay {s:+d}/{x}")
        for y in (-4, 0, 4):
            b.relay(5.5 * s, y, 22, tag=f"T3 relay {s:+d}/{y}")
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.turret(6.5 * sx, 6.5 * sy, 22, tag=f"T3 corner turret {sx:+d}/{sy:+d}")
    for s in (-1, 1):
        for y in (-4, 4):
            for z in (15, 17, 19):
                b.add("2x2x2", 9 * s, y, z, material="stone", tag="T3 buttress")
        for x in (-4, 4):
            for z in (15, 17, 19):
                b.add("2x2x2", x, 9 * s, z, material="stone", tag="T3 buttress")
    # --- T4: 8x8 crown tower (z 22..29) and mast to 43 m.
    for z, mat in ((22, "metal"), (24, "stone"), (26, "metal")):
        for x in (-3, -1, 1, 3):
            for y in (-3, -1, 1, 3):
                b.add("2x2x2", x, y, z, material=mat, tag="T4 crown")
    b.add("Structure_8x1x8", 0, 0, 28, tag="T4 deck")
    for x, y in ((-3, -3), (-3, 3), (3, -3), (3, 3)):
        b.turret(x, y, 29, tag=f"T4 turret {x}/{y}")
    b.relay(2.5, 0, 29, tag="T4 relay")
    b.relay(-2.5, 0, 29, tag="T4 relay")
    b.add("2x2x2", 0, 0, 29, material="metal", tag="mast base")
    b.add("Structure_2x8x2", 0, 0, 31, tag="mast")
    b.add("2x2x2", 0, 0, 39, material="metal", tag="mast collar")
    b.add("2x2x2", 0, 0, 41, material="glass", tag="mast beacon")
    # --- four dish masts off the plaza (x=+-20, y=+-8).
    for sx in (-1, 1):
        for sy in (-1, 1):
            dx, dy = 20 * sx, 8 * sy
            b.add("Structure_2x8x2", dx, dy, 1, tag="dish mast")
            b.add("Structure_8x1x8", dx, dy, 9, tag="dish plate")
            b.add("2x2x2", dx, dy, 10, material="glass", tag="dish lens")
            b.add("1x1x1", dx, dy, 12, material="metal", tag="dish feed")
            b.add("1x1x1", dx, dy, 13, material="glass", tag="dish feed lamp")
            b.turret(dx, 5 * sy, 10, tag=f"dish turret {sx:+d}/{sy:+d}/in")
            b.turret(dx, 11 * sy, 10, tag=f"dish turret {sx:+d}/{sy:+d}/out")
            b.relay(dx, 6 * sy, 10, tag=f"dish relay {sx:+d}/{sy:+d}")
    # --- service bays on both plaza aprons (3 rows x 7 columns = 21 each).
    for s in (-1, 1):
        y0 = 20.5 * s
        kinds = ("RepairBotContianer", "RepairBotContianer") if s < 0 else \
                ("CollectionBotContainer", "CollectionBotContainer")
        for x0, kind in zip((-5, 9), kinds):
            for dx in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
                for dy in (-2.0, 0.0, 2.0):
                    b.add(kind, x0 + dx, y0 + dy, 1, tag=f"bay {kind}")
            b.relay(x0, y0 - s, 1, tag="bay relay")
            b.add("1x1x1", x0 - 5.5, y0, 1, material="metal", tag="bay tool rack")
            if x0 == 9:
                b.add("1x1x1", x0 + 5.5, y0, 1, material="metal", tag="bay tool rack")
        # generators: gap between bays, outer corner, and the far west corner.
        b.gen(2, 20 * s, 1, tag="plaza generator")
        b.gen(18, 20 * s, 1, tag="plaza generator")
        b.gen(-20, 20 * s, 1, tag="plaza generator")
    # --- vault stack west of the plaza and a control annex east.
    b.add("CargoHold", -20, 0, 1, tag="CargoHold")
    b.relay(-20, 0, 3, tag="vault relay")
    b.add("CoinHold", -20, 0, 4, tag="CoinHold")
    b.add("TechnologyHold", -20, 0, 5, tag="TechnologyHold")
    b.add("1x1x1", -20, 0, 6, material="glass", tag="vault lantern")
    b.add("2x2x2", 20, 0, 1, material="metal", tag="control annex")
    b.add("2x2x2", 20, 0, 3, material="glass", tag="control annex")
    b.add("2x2x2", 20, 0, 5, material="metal", tag="control annex")
    # --- superstructure detail: buttresses, merlons, railings, dish piers, crates.
    for sx in (-1, 1):
        for sy in (-1, 1):
            for z, mat in ((1, "stone"), (3, "stone"), (5, "metal"), (7, "stone"), (9, "metal")):
                b.add("2x2x2", 17 * sx, 17 * sy, z, material=mat, tag="T1 corner buttress")
            b.add("2x2x2", 12 * sx, 15 * sy, 8, material="stone", tag="T1 merlon")
            b.add("2x2x2", 15 * sx, 12 * sy, 8, material="stone", tag="T1 merlon")
            b.add("2x2x2", 14 * sx, 14 * sy, 11, material="metal", tag="T1 pylon crown")
            b.add("1x1x1", 14 * sx, 14 * sy, 13, material="glass", tag="T1 pylon lamp")
            for z in (1, 3, 5):
                b.add("2x2x2", 8 * sx, 17 * sy, z, material="stone", tag="T1 wall buttress")
            # Support piers under the dish platforms.
            for px in (-2, 2):
                for py in (-3, 3):
                    for z in (1, 3, 5, 7):
                        b.add("2x2x2", 20 * sx + px, 8 * sy + py, z, material="stone",
                              tag="dish support pier")
            # corner lamps at the plaza edge.
            b.add("1x1x1", 23 * sx, 23 * sy, 1, material="metal", tag="plaza lamp post")
            b.add("1x1x1", 23 * sx, 23 * sy, 2, material="glass", tag="plaza lamp")
    # Supply crates stacked beside the service bays.
    for sy in (-1, 1):
        b.add("2x2x2", -12, 20.5 * sy, 1, material="wood", tag="supply crate")
        b.add("2x2x2", -12, 20.5 * sy, 3, material="metal", tag="supply crate")
        b.add("2x2x2", 16, 20.5 * sy, 1, material="metal", tag="supply crate")
        b.add("2x2x2", 16, 20.5 * sy, 3, material="wood", tag="supply crate")
    # Flanking gate pylons beside the vault / control annex.
    for sx in (-1, 1):
        b.add("2x2x2", 18 * sx, 0, 1, material="metal", tag="gate pylon")
        b.add("2x2x2", 18 * sx, 0, 3, material="glass", tag="gate pylon")
        b.add("2x2x2", 18 * sx, 0, 5, material="metal", tag="gate pylon")
    # T2 / T3 / T4 terrace railings.
    for x in (-7, -5, -3, -1, 1, 3, 5, 7):
        for s in (-1, 1):
            b.add("2x1x1", x, 12 * s, 15, yaw=90, material="metal", tag="T2 railing")
            b.add("2x1x1", 12 * s, x, 15, material="metal", tag="T2 railing")
    for x in (-5, -3, -1, 1, 3, 5):
        for s in (-1, 1):
            b.add("2x1x1", x, 8 * s, 22, yaw=90, material="metal", tag="T3 railing")
            b.add("2x1x1", 8 * s, x, 22, material="metal", tag="T3 railing")
    for x in (-1, 1):
        for s in (-1, 1):
            b.add("2x1x1", x, 4 * s, 29, yaw=90, material="metal", tag="T4 railing")
            b.add("2x1x1", 4 * s, x, 29, material="metal", tag="T4 railing")
    return b


# ===========================================================================
# 4. Split Gate - twin gatehouse towers, bridge span and a barbican forecourt
# ===========================================================================

def build_split_gate() -> Build:
    """Split Gate: twin 16x16 gate towers joined by a bridge over the road.

    Silhouette: two 30 m block/armour towers flank an 8 m deep bridge span at
    z 9..18 with a 24 m crest, wing walls at the outer faces, and a walled
    barbican forecourt (x 6..28, y -20..20) whose 22 x 24 m central court is
    Pike's clear pad.  Turrets defend the tower roofs (z=31.5), the bridge deck
    (z=18.5), the barbican walls (z=8.5) and the wing walls (z=8.5); service
    bays and generators line the forecourt side galleries.
    """
    b = Build("Split Gate")
    b.pad = {"x0": 6.0, "x1": 28.0, "y0": -12.0, "y1": 12.0, "zmax": 14.0}
    b.deploy = (17.0, 0.0, 5.0)
    b.yaw = 0

    # --- twin gatehouse towers: 16x16, walls to 30 m, deck at 31 m.
    for sy in (-1, 1):
        cy = 16 * sy
        inner_y, outer_y = 9 * sy, 23 * sy
        ys = [cy + (-7 + 2 * i) * sy for i in range(8)]
        for z in (0, 12, 24):
            b.add("Armor2x6x16", -2, inner_y, z, tag=f"tower {-1 if sy < 0 else 1} wall")
            b.add("Armor2x6x16", -2, outer_y, z, tag=f"tower {-1 if sy < 0 else 1} wall")
            for y in ys[1:7]:
                for x in (-9, 5):
                    for dz in (0, 2, 4):
                        b.add("2x2x2", x, y, z + dz, material="stone" if z != 24 else "metal",
                              tag="tower wall")
        for z in (6, 18):
            for xi in range(8):
                for yi in range(8):
                    if xi in (0, 7) or yi in (0, 7):
                        b.add("2x2x2", -9 + 2 * xi, cy + (-7 + 2 * yi) * sy, z + 0,
                              material="stone" if z == 6 else "metal", tag="tower ring")
                        b.add("2x2x2", -9 + 2 * xi, cy + (-7 + 2 * yi) * sy, z + 2,
                              material="stone" if z == 6 else "metal", tag="tower ring")
                        b.add("2x2x2", -9 + 2 * xi, cy + (-7 + 2 * yi) * sy, z + 4,
                              material="stone" if z == 6 else "metal", tag="tower ring")
        for x, y in ((-6, cy - 4), (2, cy - 4), (-6, cy + 4), (2, cy + 4)):
            b.add("Structure_8x1x8", x, y, 30, tag="tower deck")
        for y in (cy - 7 * sy, cy + 7 * sy):
            for x in (-9, 5):
                b.add("2x2x2", x, y, 31, material="stone", tag="tower crenel")
        for x in (-7, 3):
            for y in (cy - 6 * sy, cy - 2 * sy, cy + 2 * sy, cy + 6 * sy):
                b.turret(x, y, 31, tag=f"tower turret {sy:+d}/{x}/{y}")
        for y in (cy - 4 * sy, cy + 4 * sy):
            b.relay(-2, y, 31, tag=f"tower roof relay {sy:+d}/{y}")
        b.add("2x2x2", -2, cy, 31, material="metal", tag="tower roof block")
        b.add("1x1x1", -2, cy, 33, material="glass", tag="tower roof lamp")
        # Conduit risers on the road face and outer face of the tower.
        for z in (3, 10, 18, 24, 30):
            b.relay(2, 7.5 * sy, z, tag=f"tower inner riser {sy:+d}")
        for z in (8, 15, 22, 29):
            b.relay(2, 24.5 * sy, z, tag=f"tower outer riser {sy:+d}")
        for x in (-7, -3, 3):
            for z in (15, 21):
                b.add("1x1x1", x, 7.5 * sy, z, material="glass", tag="tower arrow slit")

    # --- bridge span over the road (clear height 9 m, springers at 7 m).
    b.add("Armor2x6x16", 0, 0, 11, yaw=90, tag="bridge beam")
    for y in range(-7, 8, 2):
        b.add("2x2x2", 0, y, 9, material="stone", tag="bridge arch chord")
    for s in (-1, 1):
        b.add("2x2x2", 0, 7 * s, 7, material="stone", tag="bridge arch springer")
        b.add("2x2x2", 2 * s, 0, 15, material="metal", tag="bridge bracket")
    b.add("Structure_12x1x10", 0, 0, 17, tag="bridge deck")
    for x, y in ((-4, -4), (-4, 4), (4, -4), (4, 4), (0, -5), (0, 5), (-2, -5), (-2, 5), (2, -5), (2, 5)):
        b.turret(x, y, 18, tag=f"bridge turret {x}/{y}")
    b.relay(0, 0, 18, tag="bridge relay")
    for x in (-4, 4):
        b.add("2x1x1", x, 0, 18, material="stone", tag="bridge merlon")
    b.add("2x2x2", 0, 0, 19, material="metal", tag="gate crest")
    b.add("2x2x2", 0, 0, 21, material="glass", tag="gate crest lamp")
    b.add("1x1x1", 0, 0, 23, material="metal", tag="gate crest rod")

    # --- wing walls on the outer tower faces (y=+-24..26).
    for sy in (-1, 1):
        b.add("Armor2x6x16", -2, 25 * sy, 0, tag="wing wall")
        for x in range(-9, 6, 2):
            b.add("2x2x2", x, 25 * sy, 6, material="stone", tag="wing parapet")
        for x in (-6, 0):
            b.turret(x, 25 * sy, 8, tag=f"wing turret {sy:+d}/{x}")
        b.relay(-2, 25.5 * sy, 8, tag=f"wing relay {sy:+d}")

    # --- barbican forecourt walls: side walls at y=+-20..22, front wall at x=28..30.
    for sy in (-1, 1):
        b.add("Armor2x6x16", 14, 21 * sy, 0, tag="forecourt side wall")
        for x in (23, 25, 27):
            for z in (0, 2, 4):
                b.add("2x2x2", x, 21 * sy, z, material="stone" if z < 4 else "metal",
                      tag="forecourt side wall")
        for x in range(7, 28, 2):
            b.add("2x2x2", x, 21 * sy, 6, material="stone", tag="forecourt parapet")
        for x in (8, 11, 14, 17, 20, 23, 26):
            b.turret(x, 21 * sy, 8, tag=f"forecourt turret {sy:+d}/{x}")
        for x in (10, 16, 22):
            b.relay(x, 21 * sy, 8, tag=f"forecourt relay {sy:+d}/{x}")
        # Outer stone plinth (3 m high) below the side walls.
        for x in range(7, 28, 2):
            for z in (0, 2, 4):
                b.add("2x2x2", x, 23 * sy, z, material="stone", tag="forecourt plinth")
    for y in (-12, 4):
        b.add("Armor2x6x16", 29, y, 0, yaw=90, tag="front wall")
    for y in (13, 15, 17, 19):
        for z in (0, 2, 4):
            b.add("2x2x2", 29, y, z, material="stone" if z < 4 else "metal", tag="front wall")
    for y in range(-19, 20, 2):
        b.add("2x2x2", 29, y, 6, material="stone", tag="front parapet")
    for y in (-18, -14, -10, -6, -2, 2, 6, 10, 14, 18):
        b.turret(29, y, 8, tag=f"front turret {y}")
    for y in (-16, -8, 0, 8, 16):
        b.relay(29, y, 8, tag=f"front relay {y}")

    # --- service galleries inside the forecourt: 4 bays x 21 bots.
    for s in (-1, 1):
        y0 = 15 * s
        kinds = ("RepairBotContianer", "RepairBotContianer") if s < 0 else \
                ("CollectionBotContainer", "CollectionBotContainer")
        for x0, kind in zip((11, 22), kinds):
            for dx in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
                for dy in (-2.0, 0.0, 2.0):
                    b.add(kind, x0 + dx, y0 + dy, 0, tag=f"bay {kind}")
            b.relay(x0, 14 * s, 0, tag="bay relay")
            if x0 == 11:
                b.add("1x1x1", 16.5, y0, 0, material="metal", tag="bay tool rack")
            else:
                b.add("1x1x1", 27.5, y0, 0, material="metal", tag="bay tool rack")
        for x in (10, 17, 24):
            b.gen(x, 19 * s, 0, tag="gallery generator")
        for x in (13, 20):
            b.add("2x2x2", x, 19 * s, 0, material="metal" if x == 13 else "wood",
                  tag="supply crate")
        # corner lamp posts at the forecourt mouth.
        for x in (7, 27):
            b.add("1x1x1", x, 19 * s, 0, material="metal", tag="lamp post")
            b.add("1x1x1", x, 19 * s, 1, material="glass", tag="lamp")

    # --- gate control vault under the bridge.
    b.add("CargoHold", -7, 5, 0, tag="CargoHold")
    b.relay(-7, 5, 2, tag="vault relay")
    b.add("CoinHold", -7, 5, 3, tag="CoinHold")
    b.add("TechnologyHold", -7, 5, 4, tag="TechnologyHold")
    b.add("1x1x1", -7, 5, 5, material="glass", tag="vault lantern")
    return b


# ===========================================================================
# 5. Storm Spire - stepped storm tower, buttress fins and a storm-court pad
# ===========================================================================

def build_storm_spire() -> Build:
    """Storm Spire: a 43 m stepped spire inside a U-shaped storm hall and court.

    Silhouette: 32x40 m block base (open-front storm hall), then 24x32,
    16x20 and 8x8 tiers stepping to a 2x2 mast, an 8x8 crown plate and a
    lightning rod at 43 m.  Stepped stone buttress fins run along both flanks
    and two long armour-finished court fins frame the 28 x 28 m storm court
    where Manta deploys.  66 turrets defend the fins, all four terraces, the
    crown and the court; 84 bots and 7 generators work inside the storm hall.
    """
    b = Build("Storm Spire")
    b.pad = {"x0": 2.0, "x1": 30.0, "y0": -14.0, "y1": 14.0, "zmax": 14.0}
    b.deploy = (16.0, 0.0, 5.0)
    b.yaw = 0

    # --- T1: 32x40 U-shaped storm hall (walls 0..6, deck 6..7), open at the court.
    for s in (-1, 1):
        for x in range(-29, 2, 2):
            for z, mat in ((0, "stone"), (2, "metal"), (4, "stone")):
                b.add("2x2x2", x, 19 * s, z, material=mat, tag="T1 flank wall")
    for y in range(-17, 18, 2):
        for z, mat in ((0, "stone"), (2, "metal"), (4, "stone")):
            b.add("2x2x2", -29, y, z, material=mat, tag="T1 back wall")
    for x in (-26, -18, -10, -2):
        for y in (-16, -8, 0, 8, 16):
            b.add("Structure_8x1x8", x, y, 6, tag="T1 deck")
    # T1 terrace ring: 16 turrets, 12 relays, railings.
    for s in (-1, 1):
        for x in (-24, -18, -12, -6):
            b.turret(x, 18 * s, 7, tag=f"T1 turret {s:+d}/{x}")
        for x in (-21, -13, -5):
            b.relay(x, 18 * s, 7, tag=f"T1 relay {s:+d}/{x}")
    for y in (-12, -4, 4, 12):
        b.turret(-28, y, 7, tag=f"T1 back turret {y}")
        b.turret(0, y, 7, tag=f"T1 front turret {y}")
    for y in (-8, 0, 8):
        b.relay(-28, y, 7, tag=f"T1 back relay {y}")
        b.relay(0, y, 7, tag=f"T1 front relay {y}")
    for x in range(-24, -3, 2):
        for s in (-1, 1):
            b.add("2x1x1", x, 20 * s, 7, yaw=90, material="metal", tag="T1 railing")
    for y in range(-17, 18, 2):
        b.add("2x1x1", -29.5, y, 7, material="metal", tag="T1 railing")

    # --- T2: 24x32 block tier (7..13) with deck 13..14.
    for z, mat in ((7, "stone"), (9, "metal"), (11, "stone")):
        for x in range(-25, -2, 2):
            for y in (-15, 15):
                b.add("2x2x2", x, y, z, material=mat, tag="T2 wall")
        for y in range(-13, 14, 2):
            for x in (-25, -3):
                b.add("2x2x2", x, y, z, material=mat, tag="T2 wall")
    for x in (-22, -14, -6):
        for y in (-12, -4, 4, 12):
            b.add("Structure_8x1x8", x, y, 13, tag="T2 deck")
    for s in (-1, 1):
        for x in (-24, -18, -12, -6):
            b.turret(x, 13 * s, 14, tag=f"T2 turret {s:+d}/{x}")
        for x in (-21, -13, -5):
            b.relay(x, 13 * s, 14, tag=f"T2 relay {s:+d}/{x}")
    for x in (-24, -4):
        for y in (-4, 4):
            b.turret(x, y, 14, tag=f"T2 side turret {x}/{y}")
        b.relay(x, 0, 14, tag=f"T2 side relay {x}")
    # --- T3: 16x20 block tier (14..20) with deck 20..21.
    for z, mat in ((14, "stone"), (16, "metal"), (18, "stone")):
        for x in range(-21, -6, 2):
            for y in (-9, 9):
                b.add("2x2x2", x, y, z, material=mat, tag="T3 wall")
        for y in range(-7, 8, 2):
            for x in (-21, -7):
                b.add("2x2x2", x, y, z, material=mat, tag="T3 wall")
    for x in (-18, -10):
        for y in (-5, 5):
            b.add("Structure_10x1x8", x, y, 20, tag="T3 deck")
    for s in (-1, 1):
        for x in (-20, -16, -12, -8):
            b.turret(x, 7 * s, 21, tag=f"T3 turret {s:+d}/{x}")
        for x in (-18, -14, -10):
            b.relay(x, 7 * s, 21, tag=f"T3 relay {s:+d}/{x}")
    for x in (-20, -8):
        for y in (-2, 2):
            b.turret(x, y, 21, tag=f"T3 side turret {x}/{y}")
        b.relay(x, 0, 21, tag=f"T3 side relay {x}")
    # --- T4: 8x8 crown tower (21..27), deck 27..28, mast to 43 m.
    for z, mat in ((21, "metal"), (23, "stone"), (25, "metal")):
        for x in (-17, -15, -13, -11):
            for y in (-3, -1, 1, 3):
                b.add("2x2x2", x, y, z, material=mat, tag="T4 crown")
    b.add("Structure_8x1x8", -14, 0, 27, tag="T4 deck")
    for x in (-17, -11):
        for y in (-3, 3):
            b.turret(x, y, 28, tag=f"T4 turret {x}/{y}")
    b.relay(-16, 0, 28, tag="T4 relay")
    b.relay(-12, 0, 28, tag="T4 relay")
    b.add("2x2x2", -14, 0, 28, material="metal", tag="mast base")
    b.add("Structure_2x8x2", -14, 0, 30, tag="mast")
    b.add("Structure_8x1x8", -14, 0, 38, tag="crown plate")
    for x in (-17, -11):
        for y in (-3, 3):
            b.turret(x, y, 39, tag=f"crown turret {x}/{y}")
    b.relay(-14, 0, 39, tag="crown relay")
    b.relay(-12.5, 0, 34, tag="mast relay")
    for z in (40, 41, 42):
        b.add("1x1x1", -14, 0, z, material="metal", tag="lightning rod")
    # --- stepped stone buttress fins along both flanks (y +-20..24).
    for s in (-1, 1):
        for x in range(-25, -2, 2):
            for z, mat in ((0, "stone"), (2, "metal"), (4, "stone")):
                b.add("2x2x2", x, 21 * s, z, material=mat, tag="buttress fin")
        for x in (-23, -19, -15, -11, -7):
            for z in (0, 2):
                b.add("2x2x2", x, 23 * s, z, material="stone", tag="buttress fin step")
        for x in (-22, -14, -6):
            b.turret(x, 21 * s, 6, tag=f"fin turret {s:+d}/{x}")

    # --- armoured court fins framing the storm court (y +-16..18, x 2..30).
    for s in (-1, 1):
        b.add("Armor2x6x16", 10, 17 * s, 0, tag="court fin")
        b.add("Armor12x6x2", 24, 17 * s, 0, yaw=90, tag="court fin")
        for x in range(3, 30, 2):
            b.add("2x2x2", x, 17 * s, 6, material="stone", tag="court fin parapet")
        for x in (4, 8, 13, 18, 23, 28):
            b.turret(x, 17 * s, 8, tag=f"court turret {s:+d}/{x}")
        for x in (6, 11, 16, 21, 26):
            b.relay(x, 17 * s, 8, tag=f"court relay {s:+d}/{x}")
        for x in (5, 9, 13, 17, 21, 25):
            for z in (0, 2):
                b.add("2x2x2", x, 19 * s, z, material="stone", tag="court fin step")

    # --- storm hall interior: 4 service bays x 21 bots, 7 generators, vault.
    for s in (-1, 1):
        y0 = 9 * s
        kinds = ("RepairBotContianer", "RepairBotContianer") if s < 0 else \
                ("CollectionBotContainer", "CollectionBotContainer")
        for x0, kind in zip((-21, -8), kinds):
            for dx in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
                for dy in (-2.0, 0.0, 2.0):
                    b.add(kind, x0 + dx, y0 + dy, 0, tag=f"bay {kind}")
            b.relay(x0, y0 - s, 0, tag="bay relay")
        for x in (0, -13, -26):
            b.gen(x, 14 * s, 0, tag="hall generator")
    b.gen(-7, 14, 0, tag="hall generator")
    b.add("CargoHold", -27, 0, 0, tag="CargoHold")
    b.relay(-27, 0, 2, tag="vault relay")
    b.add("CoinHold", -27, 0, 3, tag="CoinHold")
    b.add("TechnologyHold", -27, 0, 4, tag="TechnologyHold")
    b.add("1x1x1", -27, 0, 5, material="glass", tag="vault lantern")
    # --- finishing detail: crown merlons/rails, hall pier, front gate pillars.
    for x in (-17, -11):
        b.add("2x1x1", x, 0, 28, material="stone", tag="T4 merlon")
    for x in (-15, -13):
        for s in (-1, 1):
            b.add("2x1x1", x, 4 * s, 39, yaw=90, material="metal", tag="crown railing")
    for s in (-1, 1):
        b.add("2x2x2", -27, 17 * s, 0, material="stone", tag="hall corner pier")
        b.add("1x1x1", -27, 17 * s, 2, material="glass", tag="hall lamp")
        b.add("2x2x2", 0, 19 * s, 7, material="stone", tag="court gate pillar")
        b.add("1x1x1", 0, 19 * s, 9, material="glass", tag="court gate lamp")
    for z in (0, 2, 4):
        b.add("2x2x2", -15, 0, z, material="metal", tag="hall pier")
    return b


# ===========================================================================
# 6. Wind Arch - stepped stone arch viaduct with wind-catcher sails
# ===========================================================================

def build_wind_arch() -> Build:
    """Wind Arch: a two-pier stone arch viaduct crowned with wind-catcher sails.

    Silhouette: two 24 m block/armour piers at y=+-20 joined by a 30 m stepped
    stone arch (10 m clearance at the springings, 20 m at the crown), a 50 m
    viaduct deck at z=24..25 carrying four vertical wind-catcher sail fins
    (12-18 m tall, top at 43 m) and a central wind mast.  Defense is spread
    over the deck (z=25.5), the arch/pier ledges (z=24.5) and the ground bays;
    84 bots and 6 generators work under the arch between the piers.
    """
    b = Build("Wind Arch")
    bay_z = {0: 20, 2: 18, 4: 16, 6: 14, 8: 12, 10: 12, 12: 10, 14: 10}

    # --- two massive piers at y=+-20 (x -6..6, y 15..25), z 0..24.
    for sy in (-1, 1):
        for z in (0, 6, 12, 18):
            mat = "stone" if z in (0, 12) else "metal"
            for yc in (16, 24):
                b.add("Armor12x6x2", 0, yc * sy, z, yaw=90, tag="pier wall")
            for yc in (18, 20, 22):
                for x in (-5, 5):
                    for dz in (0, 2, 4):
                        b.add("2x2x2", x, yc * sy, z + dz, material=mat, tag="pier wall")
        # stepped buttresses on the outer face and both sides of each pier.
        for x in (-4, 0, 4):
            for z in (0, 2, 4, 6):
                b.add("2x2x2", x, 26 * sy, z, material="stone", tag="pier buttress")
        for sx in (-1, 1):
            for yc in (18, 22):
                for z in (0, 2, 4):
                    b.add("2x2x2", 7 * sx, yc * sy, z, material="stone", tag="pier buttress")

    # --- stepped stone arch spanning y -15..15, 12 m deep (x -6..6).
    for y in range(-14, 15, 2):
        z0 = bay_z[abs(y)]
        for x in (-5, -3, -1, 1, 3, 5):
            for z in (z0, z0 + 2):
                b.add("2x2x2", x, y, z, material="stone", tag="arch ring")
            for z in range(z0 + 4, 24, 2):
                b.add("2x2x2", x, y, z, material="metal" if z == 22 else "stone",
                      tag="arch spandrel")
    # Arch ribs on both outer faces following the curve.
    for y in (-12, -8, -4, 0, 4, 8, 12):
        for sx in (-1, 1):
            b.add("2x2x2", 7 * sx, y, bay_z[abs(y)] + 2, material="stone", tag="arch rib")

    # --- viaduct deck at z=24..25 (x -4..4, y -25..25).
    for y in (-20, -10, 0, 10, 20):
        b.add("Structure_10x1x8", 0, y, 24, tag="viaduct deck")
    # Deck turrets, relays, end posts.
    for x in (-3, 3):
        for y in (-22, -19, -17, -14, -10, -8, -6, 6, 8, 10, 14, 17, 19, 22):
            b.turret(x, y, 25, tag=f"deck turret {x}/{y}")
    for y in (-23, -17, -8, 8, 17, 23):
        b.relay(0, y, 25, tag=f"deck relay {y}")
    b.relay(2.5, 0, 25, tag="deck relay mid")
    b.relay(-2.5, 0, 25, tag="deck relay mid")
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add("2x2x2", 3 * sx, 24 * sy, 25, material="metal", tag="deck end post")
            b.add("1x1x1", 3 * sx, 24 * sy, 27, material="glass", tag="deck end lamp")
    # Ledge turrets along the arch / pier shoulders at z=24.
    for sx in (-1, 1):
        for y in (-20, -16, -12, -8, -4, 0, 4, 8, 12, 16, 20):
            b.turret(5 * sx, y, 24, tag=f"ledge turret {sx:+d}/{y}")

    # --- wind-catcher sails: 12 m long (x -6..6), 2 m thick, stacked on the deck.
    for y in (-12, 12):
        for z in (25, 31):
            b.add("Armor12x6x2", 0, y, z, yaw=90, tag="wind sail")
        b.add("2x2x2", 0, y, 37, material="metal", tag="sail cap")
        b.add("1x1x1", 0, y, 39, material="glass", tag="sail cap lamp")
    for y in (-4, 4):
        for z in (25, 31, 37):
            b.add("Armor12x6x2", 0, y, z, yaw=90, tag="wind sail")
    for sx in (-1, 1):
        for y in (-4, 4):
            b.add("2x2x2", 7 * sx, y, 34, material="metal", tag="sail vane tip")
        for y in (-12, 12):
            b.add("2x2x2", 7 * sx, y, 30, material="metal", tag="sail vane tip")
    # --- central wind mast between the sails (z 25..40).
    b.add("2x2x2", 0, 0, 25, material="metal", tag="wind mast base")
    b.add("Structure_2x8x2", 0, 0, 27, tag="wind mast")
    b.add("2x2x2", 0, 0, 35, material="metal", tag="wind mast collar")
    b.add("2x2x2", 0, 0, 37, material="glass", tag="wind mast vane")
    b.add("1x1x1", 0, 0, 39, material="metal", tag="wind mast rod")
    for sx in (-1, 1):
        b.add("2x2x2", 2 * sx, 0, 33, material="metal", tag="wind mast arm")

    # --- pier conduit risers connecting the ground grid to the deck relays.
    for sy in (-1, 1):
        for z in (3, 9):
            b.relay(4.5, 14.5 * sy, z, tag=f"pier riser {sy:+d}/{z}")
        b.relay(6.5, 14.5 * sy, 15, tag=f"pier riser {sy:+d}/15")
        b.relay(4.5, 14.5 * sy, 24, tag=f"pier crest relay {sy:+d}")

    # --- ground service bays under the arch + generators + vault.
    for s in (-1, 1):
        y0 = 8 * s
        kinds = ("RepairBotContianer", "RepairBotContianer") if s < 0 else \
                ("CollectionBotContainer", "CollectionBotContainer")
        for x0, kind in zip((-9, 9), kinds):
            for dx in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
                for dy in (-2.0, 0.0, 2.0):
                    b.add(kind, x0 + dx, y0 + dy, 0, tag=f"bay {kind}")
            b.relay(x0, 7 * s, 0, tag="bay relay")
        b.add("2x2x2", 7, 12 * s, 0, material="metal", tag="supply crate")
        b.add("2x2x2", -7, 12 * s, 0, material="wood", tag="supply crate")
        for x in (-13, 13):
            b.add("1x1x1", x, 12 * s, 0, material="metal", tag="lamp post")
            b.add("1x1x1", x, 12 * s, 1, material="glass", tag="lamp")
    for y in (-14, -9, -4, 4, 9, 14):
        b.gen(0, y, 0, tag="under-arch generator")
    b.add("CargoHold", -7, 0, 0, tag="CargoHold")
    b.relay(-7, 0, 2, tag="vault relay")
    b.add("CoinHold", -7, 0, 3, tag="CoinHold")
    b.add("TechnologyHold", -7, 0, 4, tag="TechnologyHold")
    b.add("1x1x1", -7, 0, 5, material="glass", tag="vault lantern")
    return b


BUILDERS = {
    "Dry Dock": build_dry_dock,
    "North Watch": build_north_watch,
    "Sky Relay": build_sky_relay,
    "Split Gate": build_split_gate,
    "Storm Spire": build_storm_spire,
    "Wind Arch": build_wind_arch,
}


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    names = list(BUILDERS)
    if argv:
        names = [n for n in names if n in argv]
        unknown = [a for a in argv if a not in BUILDERS]
        if unknown:
            print(f"unknown building(s): {', '.join(unknown)}")
            return 2
    os.makedirs(ARTIFACT_DIR, exist_ok=True)
    results = {}
    failed = False
    for name in names:
        b = BUILDERS[name]()
        if name in GARRISON:
            if b.pad is None or b.deploy is None:
                raise RuntimeError(f"{name}: build function did not define pad/deploy")
        apply_outpost(b)
        issues, m = validate_build(b)
        path = b.design.write()
        size = os.path.getsize(path)
        if size > MAX_FILE_BYTES:
            issues.append(f"file {size} bytes > 4 MB")
        ps = power_summary(b)
        results[name] = {
            "metrics": {k: v for k, v in m.items() if k != "counts"},
            "counts": m["counts"],
            "power": ps,
            "pad": b.pad,
            "deploy": b.deploy,
            "file_bytes": size,
            "issues": issues,
        }
        print(f"=== {name}: blocks={m['blocks']} height={m['height_m']}m "
              f"turrets={m['turrets']} repair={m['repair_bots']} collect={m['collection_bots']} "
              f"gen={m['generators']} relay={m['relays']} runtime={m['runtime_modules_estimate']} "
              f"file={size} bytes")
        print(f"    bounds={m['bounds_m']} foundation={m['foundation']} "
              f"foundation_radius={math.hypot(m['foundation']['length'] / 2.0, m['foundation']['width'] / 2.0):.1f}m")
        print(f"    power: supply={ps['supply']:.0f} demand={ps['demand']:.0f} "
              f"loads={ps['loads']} relays={ps['relays']} gens={ps['generators']}")
        if b.pad:
            print(f"    garrison pad={b.pad} deploy={b.deploy} yaw={b.yaw}")
        if issues:
            failed = True
            print(f"    ISSUES ({len(issues)}):")
            for issue in issues[:40]:
                print("      -", issue)
        else:
            print("    OK")
    out = os.path.join(ARTIFACT_DIR, "buildings_metrics.json")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(results, f, ensure_ascii=False, indent=1)
    print(f"\nwrote {out}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
