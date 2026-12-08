# 激光与实体炮弹

源提交为 `55ff9674`，数值取自固定基线 `a07efb538dd96963cad2bf084ca840326cdeeade` 的三款炮塔和炮弹 Prefab。满额供电时三款炮同为 45 米射程、每发 12 点伤害。激光每 0.45 秒发射一次，即时命中，光束可见 0.2 秒。实弹每 0.6 秒发射一轮，初速为炮口点速度加 42 米每秒的前向速度，最长飞行 2 秒，命中动量为 10 牛顿秒。双管同一轮按 Muzzle_1、Muzzle_2 出弹。实际效率缩放伤害和冲量，冷却按效率倒数延长。

探索通过原开火输入进入玩家炮塔，守卫与攻城守军按可见目标请求供电。炮弹飞行按球扫掠处理，按路径累计射程。实际碰撞点用于部件伤害。攻城守军发射时保存接管归属，击穿驾驶舱时再写入击杀。新版 UE 双管骨骼共用枢轴，炮口间距按网格宽度近似恢复，视觉位置待实机核对。当前光束及弹丸用短线段表现。预测瞄准与炮管后坐分别来自后续提交 `e69fc0e5` 和 `35ce8fed`。

```mermaid
flowchart LR
    A["FireExplorationTurrets / PilotGuard"] --> C["FTurretFire::Fire"]
    B["UpdateDefenderAI"] --> J["GrantDefenderTurretSearches"]
    J --> K["按原炮口顺序重搜或检查锁定视线"]
    K --> C
    C --> D["ABTBVehicle::BeginTurretVolley"]
    C --> E["LineTraceSingleByChannel"]
    C --> F["FTurretFire::Tick"]
    F --> G["SweepSingleByChannel"]
    E --> H["模式命中回调"]
    G --> H
    H --> I["ApplyTurretImpact / ApplyModuleDamage"]
```

[共享发射](../../../Source/BuiltToBreak/Private/Sim/TurretFire.cpp) · [探索入口](../../../Source/BuiltToBreak/Private/World/BTBWorldOutposts.cpp) · [攻城入口](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)

正式攻城的炮塔规模检查、扫描上限与后续采样口径见[炮塔与开火性能](2026-12-06-turret-scaling.md)。

当前 checkout 的 UE 5.9 Win64 Development Editor 编译通过。离屏 DX12 自动化 `BTB.Sim.TurretFire` 和 `BTB.Sim.VehicleTurretRig` 通过，覆盖即时激光、独立冷却、单管实弹延迟与继承速度、薄壁挡弹、动量以及双管同轮命中和炮口次序。正式菜单进入探索后的鼠标射击、Meridian 实战的击杀与奖励归属，以及画面对照待验。可在探索使用 Finch 构型，按住开火瞄准射程内据点或守卫，观察前后不同炮型的命中时机。在 Meridian 部署同类炮塔并在炮弹飞行期间切换接管，核对击杀计入发射时的操作者。

```powershell
$project = (Resolve-Path BuiltToBreak.uproject).Path
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' $project `
    '-ExecCmds=Automation RunTests BTB.Sim.TurretFire+BTB.Sim.VehicleTurretRig' `
    '-TestExit=Automation Test Queue Empty' -d3d12 -RenderOffscreen -unattended -nosound `
    "-abslog=$PWD/Saved/Logs/TurretFire-DX12.log"
```
