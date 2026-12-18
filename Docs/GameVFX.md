# 游戏特效

在 Content Browser 打开 `/Game/BTB/Art/VFX/DA_GameVFX`。在 Details 替换 Niagara System、调整爆炸和枪口缩放，或修改枪线宽度、实弹尾迹长度、激光持续时间、烟迹参数、枪口/命中光开关与维修束颜色。保存后重新进入 PIE。使用可自动结束的 Niagara System，保持枪口颜色输入 `User.Color01` 和 `User.Color02` 的类型为 Linear Color。光束网格从原点沿 +X 延伸 100 cm，宽度为 100 cm，材质通过 `Tint` 接收颜色。

| 用途 | 资产与默认表现 |
| --- | --- |
| 单、双管实弹 | 单发 `VFX_SmgBig` 提供火光、烟和火星。每个炮口的弹迹跟随实际模拟位置。 |
| 炮塔激光、攻城压制、飞行试炼 | `VFX_Laser` 提供枪口闪光，爆闪跟随实际炮口/射手；命中亮斑与火花跟随命中表面。本构建在 `DA_GameVFX` 暂时关闭枪口与命中光，仅保留光束。加色束以实际射线末端为终点，默认 0.24 秒。 |
| 无人机维修 | 绿色束连接机体和维修目标。目标离开维修范围或无人机返航时隐藏。 |
| 驾驶舱、可爆部件和陨石撞击 | `N_ExplosionAir_005` 提供火球和烟。驾驶舱使用 3.5 倍、最长 5 秒，局部爆炸使用 1.4 倍、最长 3 秒。 |

UE 5.9 Win64，面向跟随和攻城镜头。光束由两张交叉面片组成，共四个三角形。表现在本地世界生成，无碰撞。枪口禁用素材中的假弹道和动态灯，素材音效默认静音，射击和命中音效继续走游戏音频模块。每个实弹只保留一个尾迹组件，命中、跑完射程、超时或 Stage 结束时释放。驾驶舱效果由世界承载，载具移除后可以继续播放。

## 资产来源与烘焙

`VFX_SmgBig`、`VFX_Laser` 和 `T_Energy_trail_04` 来自用户提供的 `Content/WeaponBulletVFX`。`N_ExplosionAir_005` 来自用户提供的 `Content/NiagaraExplosion01`。两套本地原包仍是源资产，作者、获取记录及公开分发许可待确认。工程只使用 `Content/BTB/Art/VFX` 下保存的副本。UE 配置将原包排除在 Cook 外。

`UnrealEditor-Cmd.exe BuiltToBreak.uproject -run=BTBBakeGameVfx -unattended -NullRHI` 用 UE AssetTools 复制入选系统和依赖、重定向引用、保存资产并校验。已存在 DataAsset 时补齐未配置的专用激光网格与清场消散材质、执行 V4 烟迹库存迁移（见下节），并一次性给旧版 `M_DebrisSmoke` 追加逐团深浅输入；已有的自定义发射率/直径、材质节点、资产引用和开关保持不动，重复运行不会叠加迁移。默认项目配置已把 `/Game/BTB/Art` 纳入 Cook。项目默认禁用 Fab 编辑器插件，避免本机插件二进制与 UE 构建版本不匹配时阻断编辑器启动。

## 源码导航

```text
Source/BuiltToBreak/
├── Public/VFX/BTBVfxProfile.h
└── Private/VFX/
    ├── BTBWorldVfx.h
    ├── BTBWorldVfx.cpp
    ├── BTBLaserEffects.h
    ├── BTBLaserEffects.cpp
    ├── BTBDebrisSmoke.h
    ├── BTBDebrisSmoke.cpp
    ├── BTBDebrisDissolve.h
    ├── BTBDebrisDissolve.cpp
    ├── Tests/
    │   ├── BTBLaserEffectsTest.cpp
    │   ├── BTBVfxSoakTest.cpp
    │   ├── BTBDebrisSmokeTest.cpp
    │   └── BTBDebrisDissolveTest.cpp
    └── Editor/
        ├── BTBBakeGameVfxCommandlet.h
        ├── BTBBakeGameVfxCommandlet.cpp
        ├── BTBBakeDebrisSmoke.h
        ├── BTBBakeDebrisSmoke.cpp
        ├── BTBOrganizeArtCommandlet.h
        └── BTBOrganizeArtCommandlet.cpp
```

以下按源码推导。[配置](../Source/BuiltToBreak/Public/VFX/BTBVfxProfile.h) · [世界表现](../Source/BuiltToBreak/Private/VFX/BTBWorldVfx.cpp) · [炮塔](../Source/BuiltToBreak/Private/Sim/TurretFire.cpp) · [驾驶舱](../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp) · [区域爆炸](../Source/BuiltToBreak/Private/Gameplay/BTBEnvironmentBlast.cpp) · [维修](../Source/BuiltToBreak/Private/Bots/BTBRepairBot.cpp) · [烘焙](../Source/BuiltToBreak/Private/VFX/Editor/BTBBakeGameVfxCommandlet.cpp)

```mermaid
flowchart TD
    Load["UBTBWorldVfx::PostInitialize"] --> DA["DA_GameVFX"]
    Fire["FTurretFire::Fire"] -->|即时射线| Laser["UBTBWorldVfx::PlayLaser"]
    Fire -->|实弹发射| Shell["UBTBWorldVfx::StartShell · 传 Shooter/Mount"]
    Tick["FTurretFire::Tick"] -->|存活| Move["UBTBWorldVfx::MoveShell"]
    Tick -->|命中或到期| Destroy["DestroyComponent"]
    Reset["FTurretFire::Reset"] --> Destroy
    Combat["ABTBSiegeStage::PlayShotFeedback / ABTBPlayableGameMode::FirePlayerShot"] --> Laser
    Repair["ABTBRepairBot::UpdateRepairBeam"] --> RepairFx["UBTBWorldVfx::StartRepair / MoveRepair"]
    Cockpit["ABTBVehicle::EmitCockpitBurstIfDestroyed"] --> Explosion["UBTBWorldVfx::PlayExplosion"]
    Blast["BTB::Gameplay::ApplyEnvironmentBlast"] --> Explosion
    Explosion --> Pool["UNiagaraFunctionLibrary::SpawnSystemAtLocation"]
    Laser --> Muzzle["SpawnTrackedMuzzle · 有界爆发列表"]
    Shell --> Muzzle
    Muzzle --> MuzzleTick["Tick · TryGetTurretMuzzles / 船体局部起点"]
    MuzzleTick --> Release["IsComplete / 2 s 上限 / 关闭开关 / Deinitialize → 归还池"]
    Laser --> Pool
    Laser --> LaserPool["UBTBLaserEffects::Play · (Shooter, Mount) 槽位复用"]
    LaserPool --> LaserTick["Tick · 炮口与目标局部坐标跟踪"]
    LaserTick --> Present["Present · 光束；接触亮斑与 8 火花每帧按目标局部命中位姿定位"]
    LaserTick -->|目标失效| Fade["保持最后位姿 · 45 ms 内消退"]
    Present -->|到期| Idle["隐藏组件 · 留待复用"]
    Fade --> Idle
    End["UBTBLaserEffects::Deinitialize"] -->|世界结束| Clear["销毁组件并清空池"]
    Shell --> Pool
    Smoke["UBTBDebrisSmoke::Attach"] --> SmokeTick["Tick: |点速度| → 速率 · 预算比例"]
    SmokeTick --> Batches["共享 ISM: 淡出 + 随机深浅（自定义数据 0/1）"]
```

正式探索可用 `BTB.Editor.WorldEntry` 验证驾驶舱爆炸位置、重复伤害时只播放一次以及地形结果。`BTB.Sim.TurretFire` 验证激光即时命中、实弹延迟与双管顺序。视觉复验可从主菜单进入飞行试炼，观察开火和击毁，或在 Meridian 的跟随镜头观察实弹及维修。

2026-12-11 使用 UE 5.9 CL 60738873 验证。两套原包移出 Content 后，烘焙校验重新加载了 141 个资产包。DX12 飞行试炼录像抽帧确认激光抵达目标，驾驶舱出现爆闪、火星和烟。样帧位于本地 `LocalArtifacts/P2/Demo/P2-20261211-203127/Demo-0010.png`。维修束和陨石近景待专项画面验收，打包与高并发帧时待测。

2026-12-12：运行资产按 `VFX/Weapons`、`VFX/Destruction`、`VFX/Shared` 归类，`DA_GameVFX` 位置保留。新增 Debris 世界空间烟迹与预算，参数、制作源和实际验收见 [功能目录说明](Art-Gameplay-Organization.md)。


## 激光命中端与资源边界（2026-12-12）

参考 HY-Sandbox 的 `6aeb8ab77a20ea71203165cd75c2b98df3afad8b`，保持伤害、射程、开火间隔与阵营颜色。现有 `LaserWidth=65 cm` 和 `LaserLifetime=0.24 s` 保留，调整横截面为白亮核心、两层色晕和向末端收窄的轮廓。未命中光束的最后 13% 平滑淡出；命中光束亮到真实表面，亮斑沿法线外移 1.8 cm。默认亮斑直径 52 cm，50 ms 内快速变暗，140 ms 隐藏；八条向外火花在 160 ms 内消退。亮斑按本项目镜头距离取参考尺寸的两倍，仍可在 DataAsset 修改。

`Weapons/Laser` 内的 `M_LaserBeam`、`M_LaserContact`、`SM_LaserBeam`、`SM_LaserContact` 是真实可编辑资产；制作源为 [BTBBakeGameVfxCommandlet.cpp](../Source/BuiltToBreak/Private/VFX/Editor/BTBBakeGameVfxCommandlet.cpp) 中的解析材质图与 MeshDescription。均为项目程序化生成，不含外部纹理。光束四三角形、亮斑两三角形、火花一个八实例批次；无动态灯、阴影或碰撞。原共享光束仍供实弹和维修使用。

[UBTBLaserEffects](../Source/BuiltToBreak/Private/VFX/BTBLaserEffects.cpp) 每世界默认最多 64 组，每组三个组件、三个 MID。相同载具炮口优先复用；普通射线使用空闲组，满额时覆盖即将到期的组。目标和射手仅保存弱引用，组件由反射数组持有，世界卸载显式释放。命中点与法线保存在目标局部空间，法线正确处理非均匀和负缩放；射手仍存活时从实际炮口读取起点。表面销毁、注销或关闭碰撞后保持最后位姿并在 45 ms 内消退。攻城压制等仅提供坐标的反馈保持末端淡出，不凭空构造命中。

`BTB.VFX.LaserEndpoints` 验证命中/未命中、移动旋转与非均匀缩放、关闭表面、池饱和及 GC 后复用。`BTB.VFX.PieGcSoak` 默认运行 8 秒；传 `-BTBVfxSoakSeconds=900` 在真实 PIE 中持续 15 分钟：每 5 秒断裂、让碎片实际运动发烟、销毁、强制 GC、维修，再持续交错发射命中/未命中激光。最后停止发射并排空特效。CSV 写到当前 `UserDir` 下的 `Saved/BTBBench/vfx-pie-mem.csv`；加 `-BTBVfxCapture` 可隐藏诊断视图 UI 并保存 `LocalArtifacts/VFX/LaserEndpoints.png`。

## 残骸落地烟迹与清场消散（2026-12-12，烟迹行为已被 2026-12-15 的 V4 章节取代）

烟迹由 [BTBDebrisSmoke](../Source/BuiltToBreak/Private/VFX/BTBDebrisSmoke.cpp) 接管。V3 按世界 Z 轴点速度绝对值控制 Spawn Rate：70 cm/s 以下为零，800 cm/s 达满率，上升/下落均发射，纯水平移动不发射；移除发射器寿命与首次落地永久停发，静止后重新发生竖直运动可恢复发射。单个烟团保留 1.8 秒淡出寿命，旧 `DebrisSmokeDuration` 仅作隐藏序列化兼容输入。V3 配置为 50 团/秒、200 cm 与 2048 团；所有源按总需求比例分配预算，预留 10% 淡出余量，突发满额替换槽位；沿帧内完整移动线段插值生成。2026-12-15 起改为总速度驱动并增厚、增加逐团深浅，见下节。

清场使用 [BTBDebrisDissolve](../Source/BuiltToBreak/Private/VFX/BTBDebrisDissolve.cpp)。`Retire` 立即关闭物理、碰撞、投影和导航影响，保留原始网格及实例位姿；`Schedule` 用于建筑/机库壳的自然寿命。0.8 秒内以世界空间 12 cm 单元侵蚀遮罩和青蓝边光消散，然后销毁 Actor。覆盖战间扫描、碎片自然到期和距离回收、载具维修/卸载清场、建筑与机库壳碎片到期、机库壳维修。关卡卸载直接释放，不在结束世界时生成新效果。自然到期仍先广播原有残骸转换事件；主动清场不会额外生成战利品。

材质 `/Game/BTB/Art/VFX/Destruction/Debris/M_DebrisDissolve` 为项目原创程序化 UE Material 图，制作源为 `BTBBakeGameVfxCommandlet.cpp` 中的 `EnsureDebrisAssets`，无外部贴图。规格按 UE 5.9 Win64、跟随/攻城镜头取保守初稿：复用现有三角面与组件，每个正在清理的残骸仅一个 MID；无复制模型、额外灯或透明层，30 ms 材质更新，默认 0.8 秒结束。在 `DA_GameVFX → Debris → Cleanup` 调节材质、持续时间和颜色；Material Editor 可改侵蚀单元、遮罩与边光。Bake 仅补空引用，已有手工配置不覆盖。

以下为源码推导，非运行轨迹：

```mermaid
flowchart TD
    Spawn["Fragment / Structure / Hangar SpawnDebris"] --> Smoke["UBTBDebrisSmoke::Attach"]
    Smoke --> Air["Tick: abs(点速度.Z) → Spawn Rate · 共享预算按比例分配"]
    Air --> Ground["静止或纯水平移动: Rate=0；竖直运动恢复发射"]
    Ground --> Air
    End["源销毁 / 停止物理"] --> Stop["移除源 · 单团按寿命淡出"]
    Cleanup["TickInterwaveSweep / LifeSpanExpired / 维修与距离回收"] --> Retire["UBTBDebrisDissolve::Retire"]
    Schedule["建筑/机库壳到期"] --> Retire
    Retire --> Off["停物理/碰撞 · 停烟源 · 原网格 MID"]
    Off --> Fade["TickComponent: Progress 0 到 1"]
    Fade --> Destroy["Actor::Destroy · 世界结束释放"]
```

专项运行证据与已知完整入口失败见 [验证报告](Migration/Results/2026-12-12-debris-recovery-preview.md)。

## 烟迹全向速度、增厚与枪口/命中跟踪（2026-12-15）

V4 烟迹由 [BTBDebrisSmoke](../Source/BuiltToBreak/Private/VFX/BTBDebrisSmoke.cpp) 按**点速度大小**（`Source.Velocity.Size()`）控制 Spawn Rate：70 cm/s 以下为零，800 cm/s 达满率；上升、下落、水平与斜向运动都发烟，静止或低于门限停发，重新运动即恢复。`DA_GameVFX` 当前值：发射率 100 团/秒、烟团直径 400 cm、单团寿命 1.8 秒、预算 2048、逐团深浅范围 0.65–1.25。所有源按总发射需求比例共享预算，保留 10% 淡出余量；帧内沿移动线段插值生成。烟团显示尺寸为 `直径 × 随机尺寸(0.65–1.15) × (0.45 + 年龄/寿命)`，因此实际烟团约为 V3（200 cm）的两倍厚。

每个烟团生成时随机取得深浅倍率，写入共享 ISM 的自定义数据 1（自定义数据 0 仍为淡出）；`M_DebrisSmoke` 以 `SmokeColor × PerInstanceCustomData[1]` 作为自发光，使同一烟柱内各团更暗或更亮。材质制作源 [BTBBakeDebrisSmoke.cpp](../Source/BuiltToBreak/Private/VFX/Editor/BTBBakeDebrisSmoke.cpp) 对旧版只读淡出的材质做一次性升级（追加 `PerInstanceCustomData` 1 与 `Multiply`，保留原有节点和 `SmokeColor` 参数）；已读取自定义数据 1 的手工材质不再改动。`BTBBakeGameVfx` 只迁移库存值 50→100、200→400、激光池 64→256，并显式保存；其它自定义数值与开关保持不动，重复运行不叠加。

枪口火光与命中光：

- **枪口**：`PlayLaser` 的 `LaserMuzzle` 与 `StartShell` 的 `CannonMuzzle` 不再在生成点静止播放。[BTBWorldVfx](../Source/BuiltToBreak/Private/VFX/BTBWorldVfx.cpp) 改为可 Tick 的世界子系统，维护有界 `FBTBMuzzleBurst` 列表（`MuzzleEffectBudget=128`，超限淘汰最旧）；每个爆发以 `ManualRelease` 独占一个池化 Niagara 组件，每帧把世界位姿更新到当前 `TryGetTurretMuzzles(Mount)` 的炮口。没有炮口挂点的射手（飞行试炼/攻城袭扰的座舱起点，`Mount=INDEX_NONE`）按生成时的船体局部位姿跟随船体；射手销毁后保持最后位姿。Niagara 完成（`IsComplete`）或达到 2 秒上限后 `DeactivateImmediate + ReleaseToPool`；关闭 `bShowMuzzleEffects` 或世界结束（`Deinitialize`）也会清空并归还全部爆发。结构炮塔传 `Shooter=nullptr`，爆发留在固定炮位。
- **命中**：[BTBLaserEffects](../Source/BuiltToBreak/Private/VFX/BTBLaserEffects.cpp) 从真实 `FHitResult` 取命中表面（`GetComponent()`，缺失时回退命中 Actor 根组件），把命中点和法线存为目标局部空间，每帧按目标当前变换重算光束末端、接触亮斑与 8 条火花；目标移动、旋转、非均匀缩放和负缩放都保持贴合。接触与火花的实际组件变换在隐藏时也持续更新，因此中途打开开关不会出现停在旧世界坐标的亮斑。目标组件注销、关闭碰撞或销毁后保持最后位姿并在 45 ms 内淡出。
- **槽位与预算**：`(Shooter, Mount)` 匹配复用；结构炮塔以 `Shooter=nullptr + 稳定非负 Mount` 也拥有独立槽位，`Mount=INDEX_NONE` 的纯坐标反馈仍取空闲槽。`LaserPoolBudget` 由 64 提到 256，覆盖大型基地约 192 门炮塔错峰齐射（峰值约 92 束）与载具激光；槽位按需创建，每槽 3 个组件 + 3 个 MID，无动态灯与阴影。
- **本构建开关**：`DA_GameVFX → Weapons` 的 `bShowMuzzleEffects=false`，`Weapons|Laser` 的 `bShowHitEffects=false`；光束、实弹尾迹、维修束与爆炸保持显示。打开这两个开关即可恢复枪口与命中光；`BTB.VFX.LaserEndpoints` 与 `BTB.VFX.PieGcSoak -BTBVfxShowFlashes` 在测试内临时打开开关验证跟踪路径。
- **调用兼容**：`PlayLaser` 签名不变；`StartShell` 追加默认参数 `Shooter=nullptr, Mount=INDEX_NONE`。`FTurretFire` 传 `&Shooter, Mount`；`BTBPlayableGameMode` 的试炼射击传射手车；`BTBSiegeStage::PlayShotFeedback` 由集成方接入可选射手与真实命中。

以下为源码推导：

```mermaid
flowchart TD
    Fire["FTurretFire::Fire / 试炼开火"] --> Play["UBTBWorldVfx::PlayLaser / StartShell"]
    Play --> Muzzle["SpawnTrackedMuzzle"]
    Play --> Shots["UBTBLaserEffects::Play"]
    Muzzle --> MuzzleTick["Tick: Mount → TryGetTurretMuzzles；否则船体局部起点"]
    MuzzleTick --> MuzzleDone["IsComplete / 2 s / 开关关闭 / Deinitialize → 归还池"]
    Shots --> Match["(Shooter, Mount) 匹配 → 空闲槽 → 覆盖最旧"]
    Match --> Track["Tick: 炮口/船体起点 + 命中组件局部末端与法线"]
    Track --> Present["Present: 光束；命中时接触亮斑与 8 火花定位"]
    Track -->|表面失效| Fade["保持末位姿 · 45 ms 消退"]
    Present -->|到期| Hidden["隐藏组件 · 等待复用"]
    Smoke["UBTBDebrisSmoke::Tick"] --> Speed["|点速度| 70–800 → 0–1 → 速率 × Intensity"]
    Speed --> Emit["预算比例分配 · 线段插值 · 逐团深浅"]
    Emit --> Batch["共享 ISM 自定义数据 0=淡出 / 1=深浅"]
```

验证入口：

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' 'D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' -unattended -d3d12 -RenderOffscreen -nosplash -nosound '-ExecCmds=Automation RunTests BTB.VFX.DebrisSmoke+BTB.VFX.LaserEndpoints+BTB.Sim.TurretFire+BTB.VFX.DebrisDissolve' '-TestExit=Automation Test Queue Empty'
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' 'D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' -unattended -d3d12 -RenderOffscreen -nosplash -nosound -BTBSmokeCapture '-BTBVfxSoakSeconds=8' '-ExecCmds=Automation RunTests BTB.VFX.PieGcSoak' '-TestExit=Automation Test Queue Empty'
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' 'D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' -unattended -d3d12 -RenderOffscreen -nosplash -nosound -BTBVfxCapture -BTBVfxShowFlashes '-BTBVfxSoakSeconds=8' '-ExecCmds=Automation RunTests BTB.VFX.PieGcSoak' '-TestExit=Automation Test Queue Empty'
```

`BTB.VFX.DebrisSmoke` 断言库存烟迹数值、全向速度发射（水平/垂直同速同率、半速更低、低于门限为零）、逐团深浅范围与自定义数据、实际实例缩放、持续发射、停止排空与预算饱和。`BTB.VFX.LaserEndpoints` 断言库存开关/池上限、接触与火花组件随移动/旋转/镜像表面更新、结构炮塔 `(nullptr, Mount)` 独立槽位、真实 Finch 炮塔与实弹炮口的爆闪跟随、射手销毁后保持末位姿并释放，以及关闭开关时仅光束可见。`BTB.Editor.BurstLifetime` 回归爆炸预热与池回收。

2026-12-15 验证（UE 5.9.0 CL 61469031，Editor DLL 21:36 构建，DX12 RenderOffscreen；原始日志与 JSON 在 `LocalArtifacts/v4-work/vfx/`）：

- 烘焙：第 1 次 `BTBBakeGameVfx` 保存 `DA_GameVFX`（50→100、200→400、64→256）与 `M_DebrisSmoke`（4→6 个表达式），校验 148 个 VFX 包 0 错误 0 警告；第 2 次无写盘、校验通过（幂等）。手工值测试：临时写 Rate=91、Diameter=360、BrightnessMin=0.7 后再烘焙，三个值保持不变；恢复目标值后再烘焙无写盘。
- 回读（`verify_vfx_assets.py`，40 项全部通过）：Rate=100、Diameter=400、Min/Full=70/800、Lifetime=1.8、Budget=2048、Brightness=0.65/1.25、MuzzleEffectBudget=128、`bShowMuzzleEffects=false`、`bShowHitEffects=false`、LaserPoolBudget=256；`SmokeColor × PerInstanceCustomData[1] → Emissive`，`PerInstanceCustomData[0] → Opacity`，无贴图；`SM_DebrisSmoke` 材质槽指向 `M_DebrisSmoke`。详见 `verify_after_bake2.json`、`edit_vfx_assets.json`、`RESULTS.md`。
- 自动化：`BTB.VFX.DebrisSmoke`、`BTB.VFX.LaserEndpoints`、`BTB.VFX.DebrisDissolve`、`BTB.Sim.TurretFire` 4/4 Success；`BTB.Editor.BurstLifetime` PIE Success；`BTB.VFX.PieGcSoak` 8 秒两次 Success（8.00 s / 49 shots、8.01 s / 38 shots）。一次与 recovery 的 DX12 编辑器并行运行的诊断复跑因游戏时间落后墙钟而排空断言失败（`soak-flash2-engine.log`），独占运行时同参数通过；自动化应独占编辑器。
- 样帧：`SmokeTotalSpeed1.png`、`SmokeTotalSpeed3.png`（800 cm/s 竖直与纯水平探针同时发出增厚烟团，可见逐团明暗差异）；`DebrisDissolve-flashOn.png`（`-BTBVfxShowFlashes` 下光束与枪口爆闪）。抓帧偶发捕到编辑器视口空帧；枪口/命中跟随以自动化组件世界位姿断言为准，不以截图单独判定。

## 方块耐久和击碎

UE 5.9 / Windows，按 1 m 方块、近景 3–10 m 设计。沿用项目内的 SM_Chunks01、M_HullFinish、LocalExplosion，新增原创 M_BlockWear（无外部贴图）。在 DA_GameVFX → Destruction → Blocks 调整数量、寿命和爆闪比例。默认每次 6 片，全世界 144 片，最长 3.2 秒，最后半秒缩小；每次击碎只探测一次静态地面，碎块不阻挡射击、不结算伤害或回收。普通击碎的 Niagara 爆闪间隔至少 75 ms，可爆部件保留原爆炸。

[材质制作源](../Source/BuiltToBreak/Private/VFX/Editor/BTBBakeBlockWear.cpp)：BTBBakeGameVfx 只补缺失的 M_BlockWear，保留手改节点。使用网格 UV0、实例数据 0（损失比例）和 1（稳定种子）。轻伤变暗，裂缝随损失比例加深，剩余不足 48% 时开始显露灼热内层。每个宿主仅为受损网格建立叠层批次，满血或离开结构时移除实例；活动炮塔和万向推力器不挂静止叠层。

源码调用关系：[载具](../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)、[建筑](../Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp)、[磨损](../Source/BuiltToBreak/Private/VFX/BlockWear.cpp)、[碎块](../Source/BuiltToBreak/Private/VFX/BTBBlockBreak.cpp)。

~~~mermaid
flowchart TD
    A[FDamageModel 伤害 / 碰撞 / 修复] -. OnDurabilityChanged .-> B[ABTBVehicle::RefreshPartWear]
    B --> C[FBTBBlockWear::Update / Reset]
    D[ApplyModuleDamage / RepairLiveModule / RestoreModuleHealth] --> E[RefreshModuleWear] --> C
    F[FractureDestroyedParts 提交] --> G[UBTBWorldVfx::BreakBlock]
    D -->|直接击毁| G
    G --> H[SpawnBurst]
    G -. 世界 Tick .-> I[TickShards 移动和回收]
    J[RebuildAliveMask / RefreshSupport] --> K[BlockWear.Remove]
    L[Deinitialize] --> M[ReleaseBlockEffects]
~~~

离屏 PIE：BTB.VFX.BlockEffects 加 -BTBBlockCapture，检查 Saved/Automation/BlockWear.png、BlockBurst.png 和 BlockChips.png。BTB.VFX.PieGcSoak 另覆盖 Finch 受损、修复和断裂循环。
