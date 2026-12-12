# 游戏特效

在 Content Browser 打开 `/Game/BTB/Art/VFX/DA_GameVFX`。在 Details 替换 Niagara System、调整爆炸和枪口缩放，或修改枪线宽度、实弹尾迹长度、激光持续时间和维修束颜色。保存后重新进入 PIE。使用可自动结束的 Niagara System，保持枪口颜色输入 `User.Color01` 和 `User.Color02` 的类型为 Linear Color。光束网格从原点沿 +X 延伸 100 cm，宽度为 100 cm，材质通过 `Tint` 接收颜色。

| 用途 | 资产与默认表现 |
| --- | --- |
| 单、双管实弹 | 单发 `VFX_SmgBig` 提供火光、烟和火星。每个炮口的弹迹跟随实际模拟位置。 |
| 炮塔激光、攻城压制、飞行试炼 | `VFX_Laser` 提供枪口闪光。加色束以实际射线末端为终点，默认 0.24 秒。 |
| 无人机维修 | 绿色束连接机体和维修目标。目标离开维修范围或无人机返航时隐藏。 |
| 驾驶舱、可爆部件和陨石撞击 | `N_ExplosionAir_005` 提供火球和烟。驾驶舱使用 3.5 倍、最长 5 秒，局部爆炸使用 1.4 倍、最长 3 秒。 |

UE 5.9 Win64，面向跟随和攻城镜头。光束由两张交叉面片组成，共四个三角形。表现在本地世界生成，无碰撞。枪口禁用素材中的假弹道和动态灯，素材音效默认静音，射击和命中音效继续走游戏音频模块。每个实弹只保留一个尾迹组件，命中、跑完射程、超时或 Stage 结束时释放。驾驶舱效果由世界承载，载具移除后可以继续播放。

## 资产来源与烘焙

`VFX_SmgBig`、`VFX_Laser` 和 `T_Energy_trail_04` 来自用户提供的 `Content/WeaponBulletVFX`。`N_ExplosionAir_005` 来自用户提供的 `Content/NiagaraExplosion01`。两套本地原包仍是源资产，作者、获取记录及公开分发许可待确认。工程只使用 `Content/BTB/Art/VFX` 下保存的副本。UE 配置将原包排除在 Cook 外。

`UnrealEditor-Cmd.exe BuiltToBreak.uproject -run=BTBBakeGameVfx -unattended -NullRHI` 用 UE AssetTools 复制入选系统和依赖、重定向引用、保存资产并校验。已存在 DataAsset 时仅补齐未配置的专用激光网格与清场消散材质，再执行重载校验；保留已有资产引用与手工参数。默认项目配置已把 `/Game/BTB/Art` 纳入 Cook。项目默认禁用 Fab 编辑器插件，避免本机插件二进制与 UE 构建版本不匹配时阻断编辑器启动。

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
    Fire -->|实弹发射| Shell["UBTBWorldVfx::StartShell"]
    Tick["FTurretFire::Tick"] -->|存活| Move["UBTBWorldVfx::MoveShell"]
    Tick -->|命中或到期| Destroy["DestroyComponent"]
    Reset["FTurretFire::Reset"] --> Destroy
    Combat["ABTBSiegeStage::PlayShotFeedback / ABTBPlayableGameMode::FirePlayerShot"] --> Laser
    Repair["ABTBRepairBot::UpdateRepairBeam"] --> RepairFx["UBTBWorldVfx::StartRepair / MoveRepair"]
    Cockpit["ABTBVehicle::EmitCockpitBurstIfDestroyed"] --> Explosion["UBTBWorldVfx::PlayExplosion"]
    Blast["BTB::Gameplay::ApplyEnvironmentBlast"] --> Explosion
    Explosion --> Pool["UNiagaraFunctionLibrary::SpawnSystemAtLocation"]
    Laser --> Pool
    Laser --> LaserPool["UBTBLaserEffects::Play · 有上限的组件复用池"]
    LaserPool --> LaserTick["Tick · 炮口与目标局部坐标跟踪"]
    LaserTick --> Present["Present · 光束、接触亮斑、8 火花"]
    LaserTick -->|目标失效| Fade["保持最后位姿 · 45 ms 内消退"]
    Present -->|到期| Idle["隐藏组件 · 留待复用"]
    Fade --> Idle
    End["UBTBLaserEffects::Deinitialize"] -->|世界结束| Clear["销毁组件并清空池"]
    Shell --> Pool
```

正式探索可用 `BTB.Editor.WorldEntry` 验证驾驶舱爆炸位置、重复伤害时只播放一次以及地形结果。`BTB.Sim.TurretFire` 验证激光即时命中、实弹延迟与双管顺序。视觉复验可从主菜单进入飞行试炼，观察开火和击毁，或在 Meridian 的跟随镜头观察实弹及维修。

2026-12-11 使用 UE 5.9 CL 60738873 验证。两套原包移出 Content 后，烘焙校验重新加载了 141 个资产包。DX12 飞行试炼录像抽帧确认激光抵达目标，驾驶舱出现爆闪、火星和烟。样帧位于本地 `LocalArtifacts/P2/Demo/P2-20261211-203127/Demo-0010.png`。维修束和陨石近景待专项画面验收，打包与高并发帧时待测。

2026-12-12：运行资产按 `VFX/Weapons`、`VFX/Destruction`、`VFX/Shared` 归类，`DA_GameVFX` 位置保留。新增 Debris 世界空间烟迹与预算，参数、制作源和实际验收见 [功能目录说明](Art-Gameplay-Organization.md)。


## 激光命中端与资源边界（2026-12-12）

参考 HY-Sandbox 的 `6aeb8ab77a20ea71203165cd75c2b98df3afad8b`，保持伤害、射程、开火间隔与阵营颜色。现有 `LaserWidth=65 cm` 和 `LaserLifetime=0.24 s` 保留，调整横截面为白亮核心、两层色晕和向末端收窄的轮廓。未命中光束的最后 13% 平滑淡出；命中光束亮到真实表面，亮斑沿法线外移 1.8 cm。默认亮斑直径 52 cm，50 ms 内快速变暗，140 ms 隐藏；八条向外火花在 160 ms 内消退。亮斑按本项目镜头距离取参考尺寸的两倍，仍可在 DataAsset 修改。

`Weapons/Laser` 内的 `M_LaserBeam`、`M_LaserContact`、`SM_LaserBeam`、`SM_LaserContact` 是真实可编辑资产；制作源为 [BTBBakeGameVfxCommandlet.cpp](../Source/BuiltToBreak/Private/VFX/Editor/BTBBakeGameVfxCommandlet.cpp) 中的解析材质图与 MeshDescription。均为项目程序化生成，不含外部纹理。光束四三角形、亮斑两三角形、火花一个八实例批次；无动态灯、阴影或碰撞。原共享光束仍供实弹和维修使用。

[UBTBLaserEffects](../Source/BuiltToBreak/Private/VFX/BTBLaserEffects.cpp) 每世界默认最多 64 组，每组三个组件、三个 MID。相同载具炮口优先复用；普通射线使用空闲组，满额时覆盖即将到期的组。目标和射手仅保存弱引用，组件由反射数组持有，世界卸载显式释放。命中点与法线保存在目标局部空间，法线正确处理非均匀和负缩放；射手仍存活时从实际炮口读取起点。表面销毁、注销或关闭碰撞后保持最后位姿并在 45 ms 内消退。攻城压制等仅提供坐标的反馈保持末端淡出，不凭空构造命中。

`BTB.VFX.LaserEndpoints` 验证命中/未命中、移动旋转与非均匀缩放、关闭表面、池饱和及 GC 后复用。`BTB.VFX.PieGcSoak` 默认运行 8 秒；传 `-BTBVfxSoakSeconds=900` 在真实 PIE 中持续 15 分钟：每 5 秒断裂、让碎片实际运动发烟、销毁、强制 GC、维修，再持续交错发射命中/未命中激光。最后停止发射并排空特效。CSV 写到当前 `UserDir` 下的 `Saved/BTBBench/vfx-pie-mem.csv`；加 `-BTBVfxCapture` 可隐藏诊断视图 UI 并保存 `LocalArtifacts/VFX/LaserEndpoints.png`。

## 残骸落地烟迹与清场消散（2026-12-12）

烟迹由 [BTBDebrisSmoke](../Source/BuiltToBreak/Private/VFX/BTBDebrisSmoke.cpp) 接管，按世界 Z 轴点速度绝对值控制 Spawn Rate：70 cm/s 以下为零，800 cm/s 达满率，上升/下落均发射，纯水平移动不发射。移除发射器寿命与首次落地永久停发；静止后重新发生竖直运动可恢复发射。单个烟团仍保留 1.8 秒淡出寿命，避免无限积累。旧 `DebrisSmokeDuration` 仅作隐藏序列化兼容输入。保留现有 50 团/秒、200 cm 与 2048 团资产配置；所有源按总需求比例分配预算，预留 10% 淡出余量，突发满额替换槽位；沿帧内完整移动线段插值生成，避免前面的源占满预算后其他源周期性停发。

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
