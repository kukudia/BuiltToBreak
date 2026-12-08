# Outpost and Vehicle Graybox Asset Specification

## Purpose

This specification covers the first playable exploration outpost and Finch vehicle presentation for the UE 5.9 migration. The assets must preserve the Unity scene's readable gameplay cues while keeping the 40-ship performance path instance-based.

## Current Deliverable

| Item | Current implementation | Budget / constraint |
|---|---|---|
| Finch hull | Engine BasicShapes Cube, one `UInstancedStaticMeshComponent` per vehicle/fracture visual batch | 95 parts per Finch; no part Actor or per-part material instance |
| Hull finish | `/Game/BTB/Vehicles/Materials/M_HullFinish` with per-instance RGB and recessed panel shading | One shared material; three custom-data floats per instance |
| Outpost relay | Engine Cube/Cylinder/Cone meshes, batched ISM components | Editable Details placement; no collision on distant decoration |
| Outpost service pad | Engine Cylinder/Cube meshes, batched ISM components | Collision remains on streamed terrain only |
| Approach markers | Three editable markers with original octagonal signal housings | Three static ISM batches, 15 total instances, no collision |
| Terrain horizon | Low-resolution procedural mesh, no collision and no distance-field shadow | One shared section; skips loaded collision columns |

The visual language follows the graybox baseline: cool player hulls, warm enemy hulls, orange functional modules, dark structural frames, and a low-contrast industrial desert. No third-party mesh or texture is currently claimed as production-ready.

## Source and License

Current meshes and materials are generated or referenced from UE engine assets and project commandlets. Unity FBX candidates remain in `AssetManifest.csv` with `License=待核查` and `UEAsset=待导入`; they must not be copied into the UE content tree until the source license, attribution, import scale, collision, and LOD are recorded.

## Editor Entry Points

- `BTBBakeVehicleFinish` creates the editable shared hull material.
- `BTBBakeExploration` authors `L_ExplorationOutpost` and refreshes instanced-material usage flags.
- `BTBBakeExploration -UpgradeSignalHousings` upgrades stock cube housings and preserves custom mesh assignments.
- `L_ExplorationOutpost` remains the editable source; `L_Exploration` is the playable streamed level.

`SM_OutpostSignalHousing` uses the editable profile and UV layout in [OutpostSignalHousing.cpp](../../Source/BuiltToBreak/Private/World/Editor/OutpostSignalHousing.cpp). The source shell measures 100 cm on each axis with a centered pivot. It uses 60 triangles and one shared Outpost panel material, without textures. The three map instances retain their existing scale and transforms. The mesh ships as a saved UE asset.

## Verification

- UE 5.9 Editor build and `BTB.Sim.Vehicle` / `BTB.Sim.Fracture` automation passed before the L1 evidence changes.
- P3 exploration DX12 smoke passed with 49 collision columns, terrain editing and return streaming; opening and return screenshots are in `Saved/BTBWorld/`.
- DX12 exploration passed after upgrading the housings, with the original mesh visible on the three opening markers.
- The fixed Editor L1 fixture passed three DX12 rounds with the vehicle batch path. The performance boundary and GC configuration are recorded in [Decision D-33](DecisionLog.md).

## Next Import Gate

Use one representative licensed cockpit or relay mesh first. Verify a 1 m grid module, Z-up orientation, centimeter import scale, pivot at the module center, one material slot, simple convex collision, and a generated LOD before replacing the cube in the full fixture. Keep the source file and export preset beside the imported asset, then rerun the exploration screenshot and L1/20-ship comparison.
