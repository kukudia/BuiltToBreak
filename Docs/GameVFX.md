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

`UnrealEditor-Cmd.exe BuiltToBreak.uproject -run=BTBBakeGameVfx -unattended -NullRHI` 用 UE AssetTools 复制入选系统和依赖、重定向引用、保存资产并校验。已存在 DataAsset 时执行重载校验，保留编辑过的字段。默认项目配置已把 `/Game/BTB/Art` 纳入 Cook。项目默认禁用 Fab 编辑器插件，避免本机插件二进制与 UE 构建版本不匹配时阻断编辑器启动。

## 源码导航

```text
Source/BuiltToBreak/
├── Public/VFX/BTBVfxProfile.h
└── Private/VFX/
    ├── BTBWorldVfx.h
    ├── BTBWorldVfx.cpp
    └── Editor/
        ├── BTBBakeGameVfxCommandlet.h
        └── BTBBakeGameVfxCommandlet.cpp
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
    Shell --> Pool
```

正式探索可用 `BTB.Editor.WorldEntry` 验证驾驶舱爆炸位置、重复伤害时只播放一次以及地形结果。`BTB.Sim.TurretFire` 验证激光即时命中、实弹延迟与双管顺序。视觉复验可从主菜单进入飞行试炼，观察开火和击毁，或在 Meridian 的跟随镜头观察实弹及维修。

2026-12-11 使用 UE 5.9 CL 60738873 验证。两套原包移出 Content 后，烘焙校验重新加载了 141 个资产包。DX12 飞行试炼录像抽帧确认激光抵达目标，驾驶舱出现爆闪、火星和烟。样帧位于本地 `LocalArtifacts/P2/Demo/P2-20261211-203127/Demo-0010.png`。维修束和陨石近景待专项画面验收，打包与高并发帧时待测。

2026-12-12：运行资产按 `VFX/Weapons`、`VFX/Destruction`、`VFX/Shared` 归类，`DA_GameVFX` 位置保留。新增 Debris 世界空间烟迹与预算，参数、制作源和实际验收见 [功能目录说明](Art-Gameplay-Organization.md)。
