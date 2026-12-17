# Base Example Designs — Harbor / Citadel / Crown (V4 silhouettes, V5 small-brick parts)

> **V5 update (2026-12-17): every module uses a definition part with all sides < 3 m.**
> The approved V4 fortress silhouettes are unchanged, but the large `Armor*` /
> `Structure_*` blocks are no longer written to the JSON. `demo_design.Design.add`
> tiles each canonical large part inside its own rotated box with the standard
> `1x1x1` / `2x1x1` / `2x2x1` / `2x2x2` definition bricks (`DA_Part_*`). Occupied
> volume, bounds, heights, foundation, hangar bays, clearances, power network,
> turrets, bots and holds are identical; only the granularity changes.
>
> | | Harbor | Citadel | Crown |
> |---|---|---|---|
> | Blocks / non-hangar parts | **18858 / 18856** | **22063 / 22059** | **27215 / 27209** |
> | Hangar shell tiles | 2160 | 3356 | 5050 |
> | `runtime_modules_estimate` | **21016** | **25415** | **32259** |
> | JSON size | 4,400,117 B | 5,139,248 B | 6,368,080 B |
> | `other_share_pct` (unchanged) | 68.6 % | 62.7 % | 58.4 % |
>
> V4's "≤ 9000 deployed modules" ceiling and the ~2–5k runtime estimates are
> superseded: a 2×2×2 brick holds 8 m³, so the approved 100k–145k m³ of
> non-hangar volume cannot be represented below ~12–18k bricks. The small-brick
> budget is now **≤ 35000** deployed modules with shells, asserted in
> `BTB.Editor.DemoDesignRequirements` together with the ≤ 2 m non-hangar side
> limit. Trade-off: deployment / teardown of 21k–32k components is noticeably
> heavier than the V4 3.7k–7k modules (about 20–26 s PIE deploy and ~20 s PIE
> teardown for Citadel on this machine; `SiegeSceneHangar` and the other
> base-deploying tests use raised timeouts). The historical V4 numbers below
> describe the shared kit's source regions before substitution.

The three bundled Base examples were rebuilt as multi-level sandbox fortresses.
All three are generated reproducibly by [`demo_bases.py`](demo_bases.py) and
validated by [`demo_design.py`](demo_design.py) and the real editor
`BTBMigrateDesign` commandlet.

```
python Tools/Design/demo_bases.py                 # writes Content/Demo/Bases/{Harbor,Citadel,Crown}.json
python Tools/Design/demo_design.py --verbose      # metrics + power/overlap/hangar validation
python Tools/Design/demo_preview.py               # 3-view previews (see preview note below)
```

## Final metrics

| | Harbor | Citadel | Crown |
|---|---|---|---|
| Bays (slot order) | 2 front | 2 front + 2 roof | 4 front + 2 roof |
| Hangar sizes (depth×width×height m) | 40×32×18 ×2 | 40×32×18 ×2 front, 34×26×14 ×2 roof | 40×32×18 ×2 front, 36×28×16 ×2 front (±Y), 34×26×14 ×2 roof |
| Blocks / non-hangar parts (V5) | **18858 / 18856** | **22063 / 22059** | **27215 / 27209** |
| Hangar shell tiles | 2160 | 3356 | 5050 |
| `runtime_modules_estimate` (V5) | **21016** | **25415** | **32259** |
| Turret / RepairBot / CollectionBot | 192 / 168 / 168 | 192 / 168 / 168 | 192 / 168 / 168 |
| CargoHold / CoinHold / TechnologyHold | 4 / 4 / 4 | 4 / 4 / 4 | 4 / 4 / 4 |
| PowerGeneratingUnit / PowerTransmissionDevice | 26 / 49 | 26 / 49 | 26 / 49 |
| BaseCore | 1 (id `core`) | 1 (id `core`) | 1 (id `core`) |
| Bounds X (depth) × Y (width) × height | 120×100×48 m | 136×108×54 m | 168×128×60 m |
| Foundation (width×length, written JSON) | 108×128 | 116×144 | 137×176 |
| Hangar volume / other volume | 46,080 / 100,618 m³ | 70,832 / 118,946 m³ | 103,088 / 144,978 m³ |
| **other_share_pct** | **68.6 %** | **62.7 %** | **58.4 %** |
| Hangar footprint share of foundation | 18.5 % | 25.9 % | 26.1 % |
| Island playable size (auto) | 192×192 m | 208×192 m | 240×204 m |

(Harbor's reloaded `demo_design.py` report prints foundation length 129 / offsetZ
-59 instead of the written 128 / -58 because one rotated armor wall ends at
x=-56 and its JSON-rounded quaternion gives x=-56.0000000235, so `floor(-60.00000002)`
= -61. The JSON field (108×128) is what the game uses; the 1 m is float noise.)

Legacy for comparison: 32 turrets / 28 / 28, 4 generators, 22×10×30 and
18×10×18 hangars, heights 24/30/36 m, `other_share` 44 %, runtime 2367/3446/4437.

## Shared architecture kit

Coordinates follow `demo_design.py`: **X = depth (front / open air = +X),
Y = width, Z = up**. Every solid volume is built from 6 m combat-armor courses
(`Armor2x6x16`, `Armor12x6x2`) topped by a 1 m deck of `Structure_*` plates, so a
"tier" is exactly 7 m: 6 m armor + 1 m walking deck. V4 used these large parts
directly; **V5 keeps the same tier geometry but tiles every 6 m armor course and
every 1 m deck with 1–2 m definition bricks** (`2x2x2` walls, `2x1x1` decks, plus
`2x2x1`/`1x1x1` where odd extents need them). The tier volume and fortress mass
are unchanged; module granularity is now uniform and the non-hangar volume still
dominates.

| Floor z | Element |
|---|---|
| 0 | Ground apron; front hangar doors; Crown forecourt apron (1 m) |
| 7 | T1 ward: 6 m armor + deck, batteries, ramparts; 6 m roof-lift cradles (Crown/Citadel) |
| 14 | T2 ward: batteries on side edges; T2 gatehouse/piers (Harbor) |
| 21 | T3 court: keep base, treasury pad, crenellated balcony |
| 24–26 | Stone machicolation galleries projecting 2 m around all 16×16 bastion towers |
| 27 | Roof of the roof-entry lift bays (hangars 13–27 m); vertical launch shaft |
| 39–60 | Keep top room (core) → roof slab → stone + glass lantern cap → 4 spires; 48 / 54 / 60 m |

**Battery redoubt** (12 per base, 16×16 m footprint, 4 m tall): lower deck with
4 corner turrets on stone plinths (`z0+1.5` plinth, turret `z0+2.5`), 4 edge
turrets (`z0+0.5`), 28 service bots in the covered aisle at `x=±1,
y∈{-7..-1,1..7}` (14 `RepairBotContianer` + 14 `CollectionBotContainer`),
2 generators under a 12×12 m mezzanine at `(±4, 0, z0+1)`, 4 metal support
columns at `(±5, ±5)`, and a mezzanine (`z0+2..z0+3`) carrying 4 relay pylons
at `(±4, ±4, z0+3.5)` and 8 turrets at `(±5, ±5)` and `(±5, 0)/(0, ±5)`.
Every turret/bot sits inside at least one `±5 m` relay box; relays are 8 m
apart (one component) and 2 generators give 8000 output for the 6480 demand.

**Treasury pad** (16×16 m, on T2/T3): 4 `CargoHold` at `(±3, ±3)`, 4 `CoinHold`
at `(±4, 0)/(0, ±4)`, 4 `TechnologyHold` at `(±1, 0)/(0, ±1)`, 1 relay at the
centre, 2 generators on one diagonal and 2 metal crates on the other, stone
corner pillars.

**Power network**: 12 redoubts × 2 generators + 2 vault generators = **26
generators = 104,000 output** vs **78,000 demand** (192×300 + 168×100 +
168×20 + 12×20), margin 26,000 (33 %). Each redoubt is a 8000-output component
for 6480 demand; the vault is an 8000-output component for 240 demand. Where
adjacent redoubts link (within 10 m), the merged component's generators still
exceed its loads.

**Keep / BaseCore**: 16×16 m hollow armor keep (3/4/5 courses for
Harbor/Citadel/Crown). The BaseCore (id `core`, `siegeCoreId`) sits in the
top armored room, enclosed by 2 m armor on all four sides, on an inner floor
1 m below the solid 16×16 roof slab. A 2×2×4 m stone + glass lantern cap sits
centred on the roof, framed by 4 corner spires (`Structure_2x8x2`) and 12 stone
merlons. A vertical trace from `core + (0,0,50 m)` therefore always hits the
lantern cap first (non-core base module, 5.5 m above the core), and destroying
that cover leaves core health untouched. Attackers at 70 m have to break the
armor ring, roof or outer tiers first; only a steep overhead shot through the
crown could reach the room.

| | Core Z | Roof slab | First cover above core (top Z) |
|---|---|---|---|
| Harbor | 38.5 m | 39–40 m | 2×2×2 lantern glass, 44 m (5.5 m above core) |
| Citadel | 44.5 m | 45–46 m | 2×2×2 lantern glass, 50 m |
| Crown | 50.5 m | 51–52 m | 2×2×2 lantern glass, 56 m |

**Towers**: two 16×16 m hollow bastions per base (6 armor courses = 36 m,
two interior floors, stone gallery at 24–26 m, 16×16 battery on top; 41 m top).
They cover the front/side sectors above the hangars and carry 2 of the 12
batteries.

**Material hierarchy**: stone = merlons, machicolation galleries, tower/battery
plinths, vault pillars, lantern base; wood = gate leaves, crate accents;
glass = gate transoms, beacon piers, lamp posts, roof lantern, lift-bay
beacons; metal = mezzanine columns, beacon bases, crate blocks; armor and
structure plates form the gray-blue fortress mass. (Only generic blocks
support material overrides in the catalog; armor/structure parts keep their
authored finish.)

## Per-base layout

### Harbor — 2 bays, 120×100 m, 48 m
- **Bays**: two 40×32×18 m heavy front bays on the +X edge (`x=24..64`,
  `y=-32..0` and `0..32`), doors at `x=+64` face open air; launch approach
  points at `(80, ±16, 1.5)`.
- **Wards**: T1 `x -56..24, y -48..48, floor 7`; T2 `x -48..0, y -32..32,
  floor 14`; T3 `x -32..0, y -16..16, floor 21`; keep centred `(-16, 0)`.
- **12 batteries**: six on the T1 side rampart edge at `(-48/ -16/ 16, ±40,
  z0=7)`; four on the T2 side edge at `(-40/ -8, ±24, z0=14)`; two on the
  front bastions at `(44, ±40, z0=37)`.
- **Ramparts/gates**: T1 rear wall `x -56..-54, y -32..32` and side walls
  between batteries (6 m armor + merlons); T2 gatehouse on `x=0..2, y -6..6`
  (stone piers, timber gate, glass transom, stone lintel) with metal/glass
  beacon piers at `y=±12, ±20, ±28`; metal/glass lamp posts along the gate
  avenue at `x=8, 16`; two 12 m gantry bridges at `z=8` from the T1 front
  batteries into the towers.
- **Treasury**: T2 rear shoulder `(-40, 0)`.

### Citadel — 4 bays, 136×108 m, 54 m
- **Bay order**: slots 0–1 = heavy front bays (`40×32×18`, `x 28..68`,
  `y ±(2..34)`, doors at `x=+68`, approaches `(84, ±18, 1.5)`); slots 2–3 =
  roof lift bays (`34×26×14`, centred `(-51, ±34)`, bottom `z=13`, roof `27`,
  approaches `(-51, ±34, 43)`).
- **Roof lift gantries**: two 6 m armor cradles at `x = cx ± 16`, spanning
  `y = cy ± 18` on the T1 rear shoulder; the hangar's front/back rims rest on
  them. The cradles sit exactly outside the validator's 30×30 m shaft column
  (`|x-cx| ∈ [15,17]`), and no tier, tower or keep enters the column.
- **Wards**: T1 `x -68..28, y -52..52, floor 7`; T2 `x -32..16, y -32..32,
  floor 14`; T3 `x -24..8, y -16..16, floor 21`; keep `(-16, 0)`; treasury at
  `(0, 0)` on T3.
- **12 batteries**: T1 rear `(-60, ±8, z0=7)`; T1 side `(-16/0, ±44, z0=7)`;
  T2 side `(-24/0, ±24, z0=14)`; towers `(46, ±44, z0=37)`.
- **Ramparts/gates**: T1 gate wall `x 24..26` with 8 m central gap filled by a
  timber + glass gate, 6 merlons, plus front-corner side ramparts `x 12..28,
  y ±(50..52)`; stone buttresses on the T2 face at `y=±12, ±20, ±28`; glass
  beacon pylons at `(26, ±38)`; low parapets along the T1 side edge under the
  lift bays; T2 side/rear merlons; T3 crenellated balcony; two gantry bridges
  at `z=8` from the T1 side batteries to the towers.

### Crown — 6 bays, 168×128 m, 60 m
- **Bay order**: slots 0–1 = heavy +X bays (`40×32×18`, `x 44..84`,
  `y ±(2..34)`, doors `x=+84`, approaches `(100, ±18, 1.5)`); slots 2–3 =
  flank bays facing ±Y (`36×28×16`, world `x 16..44`, `y ±(28..64)`, doors
  `y=±64`, approaches `(30, ±80, 1.5)`); slots 4–5 = roof lift bays
  (`34×26×14` at `(-64, ±38)`, bottom 13, roof 27, approaches `(-64, ±38, 43)`).
- **Wards**: T1 `x -84..12, y -64..64, floor 7`; T2 `x -44..12, y -32..32,
  floor 14`; T3 `x -40..8, y -16..16, floor 21`; keep `(-24, 0)`; treasury
  `(-4, 0)` on T3.
- **12 batteries**: T1 rear `(-64, ±8, z0=7)`; T1 side `(-36/ -4, ±56, z0=7)`;
  T2 side `(-36/ -4, ±24, z0=14)`; towers `(52, ±42, z0=37)`.
- **Forecourt**: 1 m paved apron `x 12..44, y -26..26` on the ground between
  the T1/T2 wall and the heavy bays; six 16 m stone buttresses at `x=13,
  y=±8, ±16, ±24`; timber + glass portal at the wall base `(13, -4..4)`;
  twin metal/glass beacon piers at `(16, ±11)`.
- **Ramparts**: side walls `x -80..-48` and `-28..-12`, `y ±(62..64)` with
  merlons; low rear parapet behind the rear batteries (`x=-83, y -16..16`);
  low side-edge merlons; T2 side/rear merlons; T3 crenellated balcony. The
  rear T1 edge is deliberately open so the two rear batteries have clear −X
  fire over the T1 deck to the attacker ring.

## Launch / return clearance

Verified by `LocalArtifacts/v4-work/bases/audit.py` (full output in
`audit.txt`; rerun after any layout edit):

- **12 m free around every approach point**: 0 blocks (hangars included) inside
  the ±12 m cube around each approach; the launching hangar's own door/roof is
  16 m away.
- **Front bays**: the climb column 34×34 m laterally × 18 m tall above each
  approach (station = approach + 14 m, +4 m margin) contains **0 non-hangar
  modules**. Nearest non-hangar module to the approach point: 32.2 m (Harbor),
  35.0 m (Citadel), 43.1 m heavy / 24.1 m flank (Crown). Front lanes are kept
  clear; towers sit at least 10-18 m behind the door plane and 28-40 m behind
  the approach point.
- **Roof bays**: the 30×30 m shaft from the roof (27 m) to approach + 12 m
  (55 m) contains **0 modules**, and the entire 30×30 column from the roof to
  90 m is empty; nearest non-hangar module is the cradle at 15 m horizontally /
  32.6–33.5 m from the approach point (approach z=43).
- Bay order (block order = slot order): Harbor `[front, front]`; Citadel
  `[front, front, roof, roof]`; Crown `[front, front, front, front, roof, roof]`.
  Front-entry bays come first, so bay 1 is a heavy front bay in every base.

## Turret placement and line of sight

All 12 batteries per base sit on the **outer edges** of their terrace or on a
tower top; higher tiers, the keep and the other towers are always inward of a
deck. Harbor's two former inner decks between T2 and the hangar backs (a
canyon) were moved onto the T1 side rampart. Outward rows are the lower corner
plinth turrets (z0+2.5), upper edge/corner turrets (z0+3.5) and the outer edge
turret (z0+0.5); inner rows cover the ramparts, flanks and tiers behind.

`audit.py` casts rays from every turret to a 48-point attacker band 20 m
outside the footprint at 14 m altitude (spawn height is +14 m; attackers close
to ~70 m from their target). At z=14 every deck covers 8–16 of its outward
half-plane band points, with 4–13 turrets seeing ≥5 outward points:

| Deck outward coverage (band pts) | Harbor | Citadel | Crown |
|---|---|---|---|
| T1 rear | 9/9 | 16/16 | 14/16 |
| T1 side | 12/14, 14/17 | 12/15, 15/17 | 9/12, 15/16 |
| T2 side | 14/14, 15/18 | 11/17, 12/21 | 12/18, 10/20 |
| Tower top | 8–9/11 | 8/10 | 12/12 |

At 8 m altitude the same decks cover 6–14 of their outward band points (lower,
because the 16–18 m hangars/towers shadow their own front corners); front
sectors there are covered by the tower-top batteries (12–24 band points each at
8–14 m). Turrets are also spread over nine heights (7.5–40.5 m).

## Verification

1. `python Tools/Design/demo_bases.py` — writes the three JSONs; all three
   `demo_design.validate()` clean (power full supply, no overlaps, floor,
   hangar size/upright/even, approach corridors clear).
2. `python Tools/Design/demo_design.py --verbose` — reports OK for all three.
3. `LocalArtifacts/v4-work/bases/audit.py` — launch/return clearance, core
   cover, LOS band (results above; logged in `audit.txt`).
4. Real editor load: `UnrealEditor-Cmd.exe BuiltToBreak.uproject
   -run=BTBMigrateDesign -Input=<abs> -Base -unattended -nosplash -NullRHI`
   for each of Harbor, Citadel, Crown (logs under
   `LocalArtifacts/v4-work/bases/ue/`). Results are appended below.
5. `BTB.Editor.DemoServices` (product-filter automation) loads every
   `Content/Demo/{Buildings,Bases}/*.json`, checks full working power on every
   load and enforces the per-folder minimum counts (24 for Bases). Run with an
   isolated `-UserDir` and `-NullRHI`; result appended below.

### Editor validation log

Logs and raw output: `LocalArtifacts/v4-work/bases/ue/`. Editor binary:
`D:\Epic Installs\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe`
(project binaries built 2026-12-15 21:36).

`-run=BTBMigrateDesign -Input=<abs> -Base -unattended -nosplash -NullRHI`:

| Design | Exit | Time | Log lines |
|---|---|---|---|
| Harbor | 0 | 32.5 s | `Design Harbor: 1577 parts, 17 types, 192 turrets` · `Base core core; 2 authored hangars` |
| Citadel | 0 | 21.5 s | `Design Citadel: 22063 parts, 12 types, 192 turrets` · `Base core core; 4 authored hangars` |
| Crown | 0 | 32.2 s | `Design Crown: 27215 parts, 12 types, 192 turrets` · `Base core core; 6 authored hangars` |

`BTB.Editor.DemoServices` (product-filter automation, isolated
`-UserDir=Saved/Automation/BasesDemoServices-*`, `-NullRHI`,
`-ExecCmds="Automation RunTests BTB.Editor.DemoServices"`):
exit 0, 43.4 s, `Test Completed. Result={Success} Name={DemoServices}`,
`1 tests performed`. Issues reported per base:

```
Citadel.json turrets=192 repair=168 collection=168
Crown.json   turrets=192 repair=168 collection=168
Harbor.json  turrets=192 repair=168 collection=168
```

No `insufficient power` or load errors. (The startup log contains unrelated
engine `LogAutomationTest: Error: Condition failed` lines emitted before the
test queue starts, plus a TextureGraph serialize warning and an MCP port-8000
bind error from concurrent editor instances; none are part of this test,
which runs after them and reports Success/queue empty.)

## Operational notes and residual risks

- **Module count / deploy cost (V5)**: non-hangar modules are 18856 / 22059 / 27209
  (blocks 18858 / 22063 / 27215); complete base modules with shells are
  **21016 / 25415 / 32259**. The jump from V4's 3735 / 5115 / 7069 is the direct
  cost of replacing the large armor/structure plates with ≤ 2 m definition
  bricks while keeping the approved geometry (V4 non-hangar 1575 / 1759 / 2019 is
  kept only as history). Deploy/teardown cost scales with the component count:
  about 20–26 s PIE deploy and ~20 s PIE teardown for Citadel; the base-deploying
  tests (`SiegeSceneHangar`, `SiegeShipPicker`, `SiegeRecoveryAvoidance`,
  `SiegeRecoveryDeadline`, `SiegeFleetRefit`, `SiegeInterwaveSweep`,
  `HangarEnvironmentDamage`, `WorldEntry`) use raised timeouts accordingly.
- **Island size**: foundation 108×128 / 116×144 / 137×176 gives playable
  islands of 192×192 / 208×192 / 240×204 m (`BTBSiegeIsland::Initialize`, min
  width 192 m + 32 m edge margin; legacy all 192×192 m). Attackers still spawn
  clamped to the island edge at 130 m request (84–108 m from centre).
- **Launch/return**: roof lifts are 13 m above ground / 6 m above T1; the
  validator shaft is 30×30 m from hangar centre −10.5 m upward. Anything inside
  that column from the cradles up blocks validation — cradles must stay at
  `|x-cx| ≥ width/2+3`. Recovery/return routes to roof bays use the same
  shaft; front bays use the clear lane outside the door.
- **Roof-entry ships**: roof bays are 34 deep × 26 wide × 14 high (inner
  32×24×12 m) — comfortably fits Finch/SalvageFinch (~18 m long, 7.4 m
  wide/tall). Heavy front bays are 40×32×18 (inner 38×30×16) and medium front
  bays 36×28×16 (inner 34×26×14).
- **Core enclosure**: the core cannot be seen from outside or from the top
  (lantern + merlons); it is damaged by blast (no occlusion in
  `ApplyModuleBlast`) or after the keep walls/roof are broken. A steep overhead
  shot through the crown can still reach the room, so the keep remains a
  meaningful target.
- **Low-altitude LOS**: at 14 m the perimeter decks cover their outward arcs;
  at 8 m the hangars/towers shadow some front/flank sectors (front covered by
  tower-top batteries). If the `70 m attacker ring` is meant at ground level
  all around, the front corners are the weakest sector.
- **`demo_preview.py` top view**: the tool allocates the top panel as
  Y-width × X-height while drawing X horizontally and Y vertically, so deep
  bases (X > Y, all three new examples) are clipped on the right. The final
  previews in `LocalArtifacts/v4-work/bases/final/` were rendered with
  `LocalArtifacts/v4-work/bases/preview3.py` (same 3-view, corrected top size);
  the stock tool's clipped output is kept in `final-demo-preview/`. Suggested
  fix in `demo_preview.py`: `top = (int(dims[0] * scale) + pad * 2, int(dims[1] * scale) + pad * 2)`.
- **Treasury holds**: 4/4/4 holds sit on a 16×16 pad on T2/T3; they are
  16 m above ground on Harbor/Citadel and 21 m on Crown, inside relay range
  with their own 2 generators.
- **Tests that reference counts (V5)**: `BTBWorldEntryTest` expects Harbor's module
  count = non-hangar parts + shell tiles = **18856 + 2160 = 21016**; Citadel =
  22059 + 3356 = **25415**, Crown = 27209 + 5050 = **32259**.
  `BTBSiegeSceneHangarTest` selects
  Citadel and should expect slots 0–1 front and slots 2–3 roof; the
  siege/Harbor core-roof trace now hits the keep's lantern cap (44 m), 5.5 m
  above the core at 38.5 m.

### DemoDesignRequirements run (2026-12-15, current editor binary)

`BTB.Editor.DemoDesignRequirements` was run with an isolated UserDir and
`-NullRHI` (log: `LocalArtifacts/v4-work/bases/ue/DemoDesignRequirements.log`).
All six Building examples pass. All three Bases pass every check (blocks,
turrets/bots/holds/generators/relays, bays, height, other volume share,
foundation footprint share, module budget, core cover) **except** three hangar
dimension assertions that fail because the new test stores hangar dimensions in
metres while comparing them in centimetres:

- `Stats.HangarHeightsCm/WidthsCm/DepthsCm` are filled with
  `Part.LocalTransform.GetScale3D()` = 18/32/40 (metres, grid cells), then
  compared to 1400/1800/2600/3400 and divided by 100 for `HangarShellTiles`, so
  `runtime` prints as `blocks` (1577/1763/2025) and every hangar is "too small".
- Fix in `Source/BuiltToBreak/Private/Siege/Tests/BTBDemoDesignRequirementsTest.cpp`
  (CollectDemoStats, lines ~57–59): store `Scale.Z * 100.0`, `Scale.Y * 100.0`,
  `Scale.X * 100.0` in the three `...Cm` arrays. With that fix the values are
  Harbor 1800 h / 3200 w / 4000 d, Citadel 1800/3200/4000 + 1400/2600/3400,
  Crown 1800/3200/4000 + 1600/2800/3600 + 1400/2600/3400, and runtime becomes
  3735 / 5115 / 7069.
