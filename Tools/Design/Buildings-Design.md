# Building Example Designs (V4 silhouettes, V5 small-brick parts)

> **V5 update (2026-12-17): every module uses a definition part with all sides < 3 m.**
> The approved V4 silhouettes are unchanged, but the large `Armor*` / `Structure_*`
> blocks are no longer written to the examples. `demo_design.Design.add` now tiles
> each canonical large part inside its own rotated box with the standard
> `1x1x1` / `2x1x1` / `2x2x1` / `2x2x2` definition bricks (the assets
> `DA_Part_1x1x1`, `DA_Part_2x1x1`, `DA_Part_2x2x1`, `DA_Part_2x2x2`). Occupied
> volume, bounds, heights, foundation, power/turret/bot/hold layout, clearances and
> the outpost snapshots are identical; only the block granularity changes.
>
> | Building | V4 blocks | **V5 blocks / runtime** | V5 JSON |
> |---|---|---|---|
> | Dry Dock | 1346 | **2377** | 522,388 B |
> | North Watch | 988 | **1677** | 386,455 B |
> | Sky Relay | 902 | **3259** | 728,708 B |
> | Split Gate | 980 | **1724** | 398,906 B |
> | Storm Spire | 906 | **2199** | 512,876 B |
> | Wind Arch | 909 | **1549** | 342,813 B |
>
> All non-hangar parts are now `1x1x1`, `2x1x1`, `2x2x1`, `2x2x2` or 1–2 m
> functional modules; `BTB.Editor.DemoDesignRequirements` asserts every non-hangar
> side ≤ 2 m. The module-estimate guidance is now 900–4000. The historical V4
> numbers below (1346 etc.) describe the approved layout before this substitution;
> overlay volumes, turret/bot counts and heights did not change.

Design note for the six bundled Building examples under `Content/Demo/Buildings/`.
They are generated reproducibly by [`Tools/Design/demo_buildings.py`](demo_buildings.py)
and inspected with the shared tooling in [`demo_design.py`](demo_design.py) /
[`demo_preview.py`](demo_preview.py). Evidence (metrics, validation, previews,
UE commandlet logs) is in `LocalArtifacts/v4-work/buildings/`.

## Goal

The V3 examples were 209–346-module 2x2x2 boxes with 7–8 turrets, 7 repair bots,
7 collection bots and one generator. V4 makes every building a fortified sandbox
structure that reads at a glance:

- **Defense**: 50–66 exposed turrets (>=48 required; ~6–8x the old count) spread
  over 2–5 heights — wall walks, tower roofs, terraces, crane beams, arch ledges.
- **Bots**: 42 repair + 42 collection bots in open-fronted service bays (or a
  storm hall) arranged in rows around a bay power node, with generators adjacent.
- **Power**: 6 generators (7 for Storm Spire, which has 66 turrets) and a
  connected relay mesh with a relay at every battery cluster; every load is
  covered inside the relay's ±5 m box and full supply is verified.
- **Architecture**: stone/metal/wood/glass modular blocks. V4 authored walls with
  `Armor12x6x2` / `Armor2x6x16` and decks with `Structure_*`; V5 keeps those
  generator regions but materialises every one of them as `1x1x1` / `2x1x1` /
  `2x2x1` / `2x2x2` definition bricks (see the V5 update above).
- **Scale**: 33–43 m tall, 30–68 m long, foundation radius 35.8–44.0 m,
  1549–3259 runtime modules, ~340–730 KB JSON per file.
- **Garrisons**: North Watch = Finch, Split Gate = Pike, Storm Spire = Manta keep
  their original embedded blueprints verbatim and deploy onto a clear, open pad.

## Shared rules

### Coordinates and grid

Authoring uses `demo_design` coordinates: `x` = depth (UE X), `y` = width
(UE Y), `z` = height (UE Z), in metres. `demo_buildings.Build.add()` takes the
module's **bottom** z. All positions are integer or half-metre grid values;
only 90° yaw steps are used so the shared AABB overlap check is exact.
`Build` rejects overlaps the moment a block is placed and names both modules.

### Materials

The four material-capable blocks (`2x2x2`, `2x2x1`, `2x1x1`, `1x1x1`) carry
`stone`, `metal`, `wood` and `glass`; armor and structure parts use their
authored surfaces. Every building mixes stone masonry, metal structure, glass
observation/sensor accents and (where it fits the theme) wood decking or crates.
`Armor12x6x2` (12 m x 2 m x 6 m wall) and `Armor2x6x16` (16 m x 2 m x 6 m wall)
are used for ramparts, tower courses and piers. `Structure_10x1x8`,
`Structure_12x1x10`, `Structure_8x1x8`, `Structure_4x1x2`, `Structure_8x3x1`,
`Structure_2x8x2` and `Structure_2x3x5` provide decks, canopies, rails, lattice
pillars and beams. No `Cockpit`, `Hangar` or `BaseCore` is allowed.

### Defense layout

Turrets are always on an exposed top surface with the muzzle (module centre
+65 cm) above the neighbouring parapet, so the 65 m line-of-sight check has a
clear outward ray:

- wall walk turrets sit on 2 m stone courses at the outer edge, with low
  `2x1x1` merlons between them (merlon top is below the muzzle);
- tower/terrace turrets sit on the roof deck/terrace ring with 2x2x2 corner
  crenels that stop below the turret top;
- crane/viaduct turrets sit on the girder or deck edge, clear of the sails and
  masts;
- every turret is inside the ±5 m box of a relay on the same deck/terrace, or a
  relay directly below it, so the power network covers it at full efficiency.

### Power network

Each building's relay mesh is one connected component containing every
generator, so all covered loads draw on the full supply:

| Building | generators | supply | demand (all loads) | relays | loads |
|---|---|---|---|---|---|
| Dry Dock | 6 | 24,000 | 20,700 | 57 | 139 |
| North Watch | 6 | 24,000 | 20,700 | 59 | 139 |
| Sky Relay | 6 | 24,000 | 23,100 | 51 | 147 |
| Split Gate | 6 | 24,000 | 21,300 | 41 | 141 |
| Storm Spire | 7 | 28,000 | 24,900 | 47 | 153 |
| Wind Arch | 6 | 24,000 | 20,100 | 21 | 137 |

Demand = `300*turrets + 100*repair + 20*collection + 20*holds`. Storm Spire has
66 turrets, so six generators (24,000) would not cover 24,900; it uses seven
(28,000) instead. Relay topology follows the architecture: rows spaced <=8 m
along wall walks and terraces, risers in tower shafts and pier faces, and
short bridge chains across crane girders/viaduct decks. The generator box
connection range (±10 m per axis) allows a generator placed on a deck or yard
floor to join either a local relay or the row above it.

### Bot service bays and vaults

84 bots = 4 bays x 21 bots, arranged as 7 columns x 3 rows (1.5 m column pitch,
2 m row pitch, 5 m x 5 m footprint). The bay relay sits in a gap between rows
and covers every bot inside ±5 m; the bay's generator is 7 m from the relay
(inside the generator connection range). Bays are open on at least one side:
under a rampart lean-to (Dry Dock), in side courtyards (North Watch), on plaza
aprons (Sky Relay), in the barbican galleries (Split Gate), inside the
open-fronted storm hall (Storm Spire) and under the arch between the piers
(Wind Arch). Holds (`CargoHold`, `CoinHold`, `TechnologyHold`) are stacked in a
vault with its own relay, connected to the nearest power node.

### Garrison pads

The three outpost buildings keep the original `outpost.garrison[].blueprint`
snapshots (Finch 95 parts, Pike 120, Manta 116) byte-for-byte; only
`position`, `yaw`, `enabled=true` and `activationDistance=45` are authored.
Each deployment is moved from the old off-site point `(x=16, y=7, z=12)` into a
clear open court:

| Building | guard | bot footprint (X x Y) | pad (X x Y x H) | deploy JSON (x=Y, y=Z, z=X) | guard AABB in authoring space |
|---|---|---|---|---|---|
| North Watch | Finch | 18 x 18 x 8 m | 24 x 24 x 14 m (0..24, -12..12) | (0, 5, 12) | x 3..21, y -9..9, z 0.5..8.5 |
| Split Gate | Pike | 22 x 18 x 8 m | 22 x 24 x 14 m (6..28, -12..12) | (0, 5, 17) | x 6..28, y -9..9, z 0.5..8.5 |
| Storm Spire | Manta | 26 x 14 x 8 m | 28 x 28 x 14 m (2..30, -14..14) | (0, 5, 16) | x 3..29, y -7..7, z 0.5..8.5 |

`demo_buildings.py` asserts that no module intersects the pad volume and that
the guard AABB fits inside the pad (guard origin at z=5 m is snapped to the
plateau + 40 cm at spawn, matching the actual bounds z 0.5..8.5 m). The pads
are inside the world footprint (module bounds + 1 m), so the guard deploys on
the flat site plateau rather than in the blend ring. Non-garrison buildings
keep `outpost.enabled=false` with an empty garrison.

## Buildings

### Dry Dock — twin-gantry shipyard over a drydock cradle

*Silhouette*: a 48 m slipway between two 7 m stone/metal quays; a 32 m keel,
11 ribs, forward/aft hull decks and a bridge/vault tower sit in the basin; two
29 m gantry portals at the slipway ends (X=±22) carry a 38 m overhead crane
girder (z=32..38) with trolley, cab and hanging hook; a 6 m caisson gate closes
the -X mouth, and 8 m stone buttress piers rhythm the outer quay faces.

*Defense (52)*: 16 rampart turrets on the 13 m armoured walls at y=±23
(z=13.5); 22 turrets on the inner quay edge at y=±15 (z=7.5); 8 on the portal
cross-beams at z=32.5; 6 on the crane girder at z=38.5. Nine turret heights
from 7.5 m to 38.5 m.

*Bots & power*: six service bays on the quays (3 per side, 14 bots each: 7
columns x 2 rows) under `Structure_4x1x2` lean-to canopies that meet the
rampart wall; one generator per bay at the bay end, a relay on a central post
in each bay. Two relay rows (inner quay z=7 and rampart z=13) are joined by
leg risers up the gantry pillars; the crane girder carries four relays; a
conduit mast from the hull bridge reaches the girder. The vault (CargoHold,
CoinHold, TechnologyHold) sits on the hull bridge deck beside that mast.

*Verification*: 2377 modules (V5 small bricks), height 41.0 m, bounds x -24..24, y -26..26,
foundation 57x60 m (41.4 m radius), 57 relays, supply 24,000 / demand 20,700.
Garrison: none.

### North Watch — bastion keep with corner towers, rampart and gatehouse

*Silhouette*: a square curtain wall (9 m, armoured 0..6 m plus a 2 m stone
walk) between four 8x8 corner bastions that step into 4x4 shafts capped at
32 m; a three-tier stepped keep rises against the back wall to 33 m; a 12 m
wide gatehouse with a 4 m gate passage projects from the front wall to 17 m.
The 24 x 24 m open parade ground between keep and gate is Finch's pad.

*Defense (52)*: 28 wall-walk turrets at z=8.5 (8 on each side wall, 8 on the
back wall, 4 on the front wall either side of the gatehouse); 16 tower-roof
turrets at z=31.5 (4 per tower); 4 keep-roof turrets at z=32.5; 4 gatehouse
turrets at z=16.5.

*Bots & power*: four 21-bot bays (7 columns x 3 rows) in the side courtyards
at y=±20 (2 repair bays on the left, 2 collection bays on the right), with a
central bay relay and tool racks; generators sit against the curtain wall at
(2, ±22.5) and (15, ±22.5), plus two at the keep front (-7, ±3). A courtyard
relay row at y=±16 links the wall relay rows (dy 9, dz 8) and the keep conduit;
the keep front carries a relay riser (z=2/5/8) up to the conduit mast on the
keep base deck (z=12/20/27) and the roof relay (z=32); gatehouse risers at
(27, ±6.5) join the front wall relays to the roof relay. Vault stack on the
keep base deck at (-11, 5).

*Verification*: 1677 modules (V5 small bricks), height 33.0 m, bounds x -26..28, y -26..26,
foundation 63x60 m (43.5 m radius), 59 relays, supply 24,000 / demand 20,700.
Garrison: Finch on the 24 x 24 x 14 m pad at (0..24, -12..12), deploy
(0, 5, 12).

### Sky Relay — stepped relay terraces with corner dishes and a 43 m mast

*Silhouette*: a 48x48 service plaza; a 32 m armoured terrace (z=7) with
railings and corner junction pylons; 24 m, 16 m and 8 m block terraces stepping
to a 2x2 mast with collar, 41..43 m glass beacon; four 14 m dish masts on
support piers at (±20, ±8) with 8x8 dishes and glass lenses; stair-stepped
stone buttresses and a central control annex / vault pair.

*Defense (60)*: 16 turrets on the T1 terrace (z=8.5); 16 on the T2 terrace
(z=15.5); 16 on the T3 terrace (z=22.5); 4 on the T4 crown deck (z=29.5);
8 on the dish pads (z=10.5, two per dish). Relay rings on every terrace connect
through corner relays and the T1→T4 chain; dish relays connect to the T1 corner
relays.

*Bots & power*: 4 bays x 21 bots on the two plaza aprons at y=±20.5 (repair on
the -Y apron, collection on the +Y apron); six generators at the bay gaps and
plaza corners (2/18/-20, ±20). Bay relays connect up to the T1 ring. The vault
(CargoHold, CoinHold, TechnologyHold) is the west plaza stack at (-20, 0),
connected to the dish relay; the control annex mirrors it at (20, 0).

*Verification*: 3259 modules (V5 small bricks), height 43.0 m, bounds x ±24, y ±24, foundation
56x56 m (39.6 m radius), 51 relays, supply 24,000 / demand 23,100. Garrison:
none.

### Split Gate — twin gatehouses, bridge span and barbican forecourt

*Silhouette*: two 16x16 gate towers (X -10..6, Y ±8..24) built from alternating
armour and stone/metal block courses to a 31 m deck with 33 m crenels and 4x4
roof blocks; an 8 m deep bridge span (z=9..17, 9 m road clearance, 7 m at the
springers) with a 10x12 m deck at z=17 and a 24 m gate crest; 2 m wing walls on
the outer tower faces; and a 22 m long barbican forecourt (side walls at
y=±20..22, front wall at x=28..30) framing the 22 x 24 m pad where Pike
deploys.

*Defense (54)*: 16 tower-roof turrets at z=31.5 (8 per tower, two roof relays
each); 10 bridge-deck turrets at z=18.5; 14 forecourt side-wall turrets at
z=8.5 (7 per side); 10 front-wall turrets at z=8.5; 4 wing-wall turrets at
z=8.5.

*Bots & power*: four 21-bot bays in the forecourt galleries at y=±15 (rows
y=13/15/17) with tool racks and supply crates; three generators per side along
the forecourt wall at y=±19 (x=10/17/24). The vault (CargoHold, CoinHold,
TechnologyHold) is the gate-control stack under the bridge at (-7, 5).
Relay risers run up both the road face (z=3/10/18/24/30) and the outer face
(z=8/15/22/29) of each tower, joining roof relays, the bridge relay, wing and
forecourt relays, and the vault.

*Verification*: 1724 modules (V5 small bricks), height 34.0 m, bounds x -10..30, y -26..26,
foundation 49x60 m (38.7 m radius), 41 relays, supply 24,000 / demand 21,300.
Garrison: Pike on the 22 x 24 x 14 m pad at (6..28, -12..12), deploy
(0, 5, 17).

### Storm Spire — stepped storm tower, buttress fins and a storm-court pad

*Silhouette*: a 32x40 m U-shaped block base (0..6 m) with an open-front storm
hall under a 7 m terrace; 24x32, 16x20 and 8x8 block tiers stepping to a 28 m
crown; a 2x2 mast, 8x8 crown plate and lightning rod at 43 m; stepped stone
buttress fins on both flanks (y=±20..24) with ground-level turrets; and two
armoured court fins (y=±16..18, x 2..30) with outer steps framing the 28x28 m
storm court where Manta deploys.

*Defense (66)*: 6 fin turrets at z=6.5; 16 T1 ring turrets at z=7.5; 12 T2
turrets at z=14.5; 12 T3 turrets at z=21.5; 4 T4 turrets at z=28.5; 4 crown
turrets at z=39.5; 12 court-fin turrets at z=8.5 (6 per fin). That is 66
turrets, so the building carries 7 generators (28,000 supply vs 24,900 demand).

*Bots & power*: the open-fronted storm hall (x -28..2, y -18..18, 6 m clear)
holds four 21-bot bays at (±9, -21/-8) and seven generators (0/±14, -13/±14,
-26/±14, -7/14); the vault stack (CargoHold, CoinHold, TechnologyHold) stands
at (-27, 0) against the back wall. Bay relays link to the T1 ring; T1..T4
rings and the crown plate are chained through relays at each tier (7 m rises).
The two court fins carry five relays each, joined to the T1 front relays.

*Verification*: 2199 modules (V5 small bricks), height 43.0 m, bounds x -30..30, y -24..24,
foundation 68x56 m (44.0 m radius), 47 relays, supply 28,000 / demand 24,900.
Garrison: Manta on the 28 x 28 x 14 m storm court at (2..30, -14..14), deploy
(0, 5, 16).

### Wind Arch — stepped stone arch viaduct with wind-catcher sails

*Silhouette*: two 24 m block/armour piers at y=±20 with buttresses; a 30 m
stepped stone arch (12 m deep, 10 m clearance at the springings, 20 m at the
crown) with arch ribs; a 50 m viaduct deck at z=24..25; four vertical
wind-catcher sail fins — two at y=±12 stacked 12 m (top 37 m), two at y=±4
stacked 18 m (top 43 m) — plus vane tips and a central 40 m wind mast; 84 bots
and 6 generators work under the arch between the piers.

*Defense (50)*: 28 deck turrets at z=25.5 along x=±3; 22 ledge turrets at
z=24.5 on the arch/pier shoulders at x=±5. Deck relays at y=0/±8/±17/±23 link
the ledge/pier crest relays, and pier risers (z=3/9/15, crest at z=24) tie the
deck grid to the ground grid.

*Bots & power*: four 21-bot bays under the arch at (x=±9, y=±8) (repair on -Y,
collection on +Y); six generators along the arch centreline at y=-14,-9,-4,4,9,14;
supply crates and lamps at the bay mouths; the vault stack (CargoHold, CoinHold,
TechnologyHold) at (-7, 0).

*Verification*: 1549 modules (V5 small bricks), height 43.0 m, bounds x -14..14, y -27..27,
foundation 36x62 m (35.8 m radius), 21 relays, supply 24,000 / demand 20,100.
Garrison: none.

## Verification workflow

```powershell
$py = 'C:\Users\12046\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
& $py Tools/Design/demo_buildings.py                # regenerate + validate all six
& $py Tools/Design/demo_design.py --verbose Content/Demo/Buildings/*.json
& $py Tools/Design/demo_preview.py Content/Demo/Buildings/*.json --out LocalArtifacts/v4-work/preview --scale 5.5
& $py LocalArtifacts/v4-work/buildings/verify_buildings.py
```

Real engine load (per file, ~12–22 s each, exit 0, 0 errors/0 warnings):

```powershell
& 'D:\Epic Installs\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' `
  'D:\git_projects\UE\BuiltToBreak\BuiltToBreak.uproject' `
  -run=BTBMigrateDesign '-Input=D:\git_projects\UE\BuiltToBreak\Content\Demo\Buildings\North Watch.json' `
  -unattended -nosplash -NullRHI
```

Recorded results:

| Building | BTBMigrateDesign log line |
|---|---|
| Dry Dock | `Design Dry Dock: 2377 parts, 12 types, 52 turrets` |
| North Watch | `Design North Watch: 1677 parts, 11 types, 52 turrets` |
| Sky Relay | `Design Sky Relay: 3259 parts, 11 types, 60 turrets` |
| Split Gate | `Design Split Gate: 1724 parts, 11 types, 54 turrets` |
| Storm Spire | `Design Storm Spire: 2199 parts, 11 types, 66 turrets` |
| Wind Arch | `Design Wind Arch: 1549 parts, 11 types, 50 turrets` |

Additional checks performed by the generator / verifier:

- `demo_design.validate()`: no overlaps, no floor penetration, no forbidden
  parts, integer grid sizes, full-power replica clean.
- `demo_design` bounds within ±30 m, height 26–44 m, foundation radius ≤45 m,
  file size <4 MB, runtime modules 900–4000 (V5).
- Outpost blueprints compared against `LocalArtifacts/v4-work/buildings/before/
  original_buildings.json`; garrisons verified verbatim, pad volume clear of
  modules, guard AABB inside the pad.
- Generator idempotency: running `demo_buildings.py` twice produces identical
  file hashes.

## Evidence and artifacts

- `LocalArtifacts/v4-work/buildings/buildings_metrics.json` — generator metrics.
- `LocalArtifacts/v4-work/buildings/verification.json` — independent verification.
- `LocalArtifacts/v4-work/buildings/preview/*.png` + `contact_sheet.png` — final 3-view previews.
- `LocalArtifacts/v4-work/buildings/before/` — original JSON snapshot, outposts and before previews.
- `LocalArtifacts/v4-work/buildings/ue_migrate_*.log` — UE 5.9 commandlet logs.
- `LocalArtifacts/v4-work/preview/<Building>.png` — same previews in the shared preview directory.

## Residual risks / open items

1. **Automation is covered by the lead's integrated run**: `BTB.Editor.DemoServices`
   (UE power grid), `BTB.Editor.OutpostExamples` (copy all six + world building
   library), `GeneratedOutpost`, `DemoDesignRequirements` and
   `ExplorationBuildingDefense` are part of the full `BTB` suite the lead runs
   after `Build12` (editor binary succeeded 22:04:48 with these six JSONs and
   the new Bases in `Content/Demo`). This stream therefore did not run a
   separate automation slot. The Python power replica matches
   `PowerNetwork.cpp` and shows every load covered with >= 900 W margin; the
   UE-side suite result is reported by the lead.
2. **World streaming footprint**: the new footprints are much larger than V3
   (world footprint = module bounds + 1 m: 42–62 m per side vs ~22 m). The
   building-site planner spaces sites from the widest template plus 12 m and
   grounds each site on a terrain plateau with a 6 m blend; sites near the
   world edge are rejected as before. `BTB.World.BuildingSites` should confirm
   the spacing/edge behaviour with the new templates.
3. **Turret count vs power margin**: Sky Relay (60 turrets) and Wind Arch (50)
   run at 24,000 supply against 23,100 / 20,100 demand; Storm Spire (66) uses
   seven generators. If future edits remove a generator or add turrets, re-run
   `demo_buildings.py` — the power check fails loudly.
4. **Garrison pad edges**: Split Gate's Pike pad is exactly 22 m in X and the
   guard blueprint fills it (x 6..28). Guard origin z=5 m keeps the spawned
   bounds at z 0.5..8.5 m; the pad is 14 m clear. If the Pike blueprints change
   in future, update `b.pad` / `b.deploy` and the guard-fit assert will catch
   mismatches.
5. **Visual check scope**: previews are orthographic Pillow renders (top/side/
   front). UE in-editor/PIE visual review of materials, turret muzzle
   visibility and bot launch paths still happens in the lead's integrated
   editor run; the designs keep turrets on exposed tops and bots in open bays.
6. **Foundation metadata rounding**: rotated modules are stored with 8-decimal
   quaternions, so the JSON foundation is computed from the same quantised
   rotations as readers (stored == read-back). World `FromModuleBounds` still
   applies its own 1 m margin and ±0.1 m tolerance.
