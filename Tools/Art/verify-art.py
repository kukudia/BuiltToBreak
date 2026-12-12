"""Read-only UE Python audit: reload functional art, reject old dependencies, and report editable thrust/VFX values."""

import json
from pathlib import Path

import unreal


def main():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.search_all_assets(True)
    registry.scan_paths_synchronous(["/Game/BTB"], force_rescan=True)
    assets = registry.get_assets_by_path("/Game/BTB", recursive=True)
    options = unreal.AssetRegistryDependencyOptions(
        include_soft_package_references=True,
        include_hard_package_references=True,
        include_searchable_names=False,
        include_soft_management_references=False,
        include_hard_management_references=False,
    )
    legacy = (
        "/Game/BTB/Art/Parts/",
        "/Game/BTB/Art/Workshop/",
        "/Game/BTB/Art/PolygonSciFiSpace/",
        "/Game/BTB/Art/VFX/NiagaraExplosion01/",
        "/Game/BTB/Art/VFX/WeaponBulletVFX/",
        "/Game/BTB/Parts/",
        "/Game/BTB/Physics/",
        "/Game/BTB/Siege/",
    )
    problems = []
    loaded = 0
    thrusters = []
    for asset in assets:
        package = str(asset.package_name)
        if package.startswith("/Game/BTB/Art/"):
            if asset.is_redirector():
                problems.append(f"Redirector remains: {package}")
            if not asset.get_asset():
                problems.append(f"Cannot load: {package}")
            loaded += 1
        for dependency in registry.get_dependencies(asset.package_name, options):
            if str(dependency).startswith(legacy):
                problems.append(f"Legacy dependency: {package} -> {dependency}")
        if "/Data/Parts/Definitions/" in package:
            obj = asset.get_asset()
            if obj.get_editor_property("bHasThrust"):
                thrust = obj.get_editor_property("Thrust")
                thrusters.append({
                    "asset": package,
                    "max_n": thrust.get_editor_property("MaxThrustN"),
                    "rate_n_per_s": thrust.get_editor_property("MaxThrustChangeRateNPerSec"),
                })
    profile = unreal.load_asset("/Game/BTB/Art/VFX/DA_GameVFX")
    fields = ["TracerLength", "TracerWidth", "LaserWidth", "LaserLifetime"]
    values = {name: profile.get_editor_property(name) for name in fields}
    values["smoke_mesh"] = str(profile.get_editor_property("DebrisSmokeMesh"))
    result = {"art_packages_loaded": loaded, "vfx": values, "thrusters": thrusters, "problems": problems}
    output = Path(unreal.Paths.project_saved_dir()) / "ArtVerification.json"
    output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log(f"BTB Art audit: {loaded} assets, {len(problems)} problems; report {output}")
    if problems:
        raise RuntimeError("\n".join(problems))


if __name__ == "__main__":
    main()
