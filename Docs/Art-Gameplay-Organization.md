# 按功能维护美术资产

## 当前目录

```text
Content/BTB/Art/
├── Bots/                         维修与采集机体、容器图标
├── Cargo/                        三类货舱网格、材质与图标
├── FlightControl/                驾驶舱模型与 Icons
├── Power/                        发电与传输模型、Icons
├── Propulsion/                   主、全向与悬浮推进模型、Icons
├── Shared/SpaceKit/              跨功能共用的本地供应商材质、骨架与纹理
├── Structure/                    建筑材质与结构块图标
├── Weapons/                      炮塔模型与 Icons
└── VFX/
    ├── DA_GameVFX                共用特效参数
    ├── Destruction/              爆炸及依赖
    │   └── Debris/               烟迹与清场溶解网格/材质
    ├── Weapons/                  枪口、弹迹及依赖
    └── Shared/                   激光/维修共用束网格与材质
```

`BTBOrganizeArt` 用 AssetTools 迁移，保存旧新路径清单到 `Saved/ArtAssetMoves.csv`。加载工程内引用包，修正软引用并重存含旧导入表的包，成功后才移除 Redirector。重复执行不会重复放大参数。已有自定义 VFX 值保留；只将旧默认值升级。`BTBBakePartArt`、`PartArt::MeshPackage / IconPackage / CopiedPackPackage` 和 Bot 加载入口使用相同功能规则。商业来源和许可沿用 [PartArt](Migration/PartArt.md) 与 [GameVFX](GameVFX.md)。

此前数据目录移动的加载入口已同步至 `/Game/BTB/Data/{Parts,Physics,Siege}`，CoreRedirects 保留旧包输入兼容，Cook 同步使用新目录。

## 推力与面板

所有推进器均使用部件 Data Asset 的 `MaxThrustN` 与 `MaxThrustChangeRateNPerSec`。后者单位为 N/s，上升、下降共用一个最大速率。零速率保持当前值；失电只把目标推力置零，实际推力继续按上一步输出衰减。销毁/移除推进器和停止物理仿真不保留残余施力。Universal 喷口未对齐时目标为零，残余力沿当前喷口轴施加，避免切键时瞬间关闭。机库自动引导也使用该限制；悬浮与机库共用固定步升力状态。

F1/F2 与普通 Canvas HUD 同层，打开后不隐藏机库标记，不重排战报、名牌或通知，不阻止 Ship Actions 显示工具按钮，也不全局阻塞选舰、机库确认、波次操作和飞行。点击命中面板按钮时按正常 HUD 命中测试消费。可出现遮挡；暂停 UMG 保持更高层。F1/F2 两面板仍互斥。

以下为源码推导：[载具](../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)、[悬浮](../Source/BTBRuntime/Private/Sim/BTBSimulationSubsystem.cpp)、[引导](../Source/BuiltToBreak/Private/Sim/BTBVehicleHangarGuidance.cpp)、[烟迹](../Source/BuiltToBreak/Private/VFX/BTBDebrisSmoke.cpp)。

```mermaid
flowchart TD
    Input["ABTBVehicle::StepPropulsion / StepHangarGuidance"] --> Target["供电 + 输入 + 喷口对齐 → 目标推力"]
    Hover["UBTBSimulationSubsystem::StepHover"] --> Target
    Target --> Rate["StepThrustRateLimit: 上一步实际力 ± 变化率 × 仿真步长"]
    Rate --> Force["ApplyThrusterForce / IUnitBody::ApplyHoverThrust / Hull::AddForce"]
    Rate --> View["GatherThrusterReadings → UpdateThrusterJets"]
    Debris["ABTBFragment::InitializeFragment / ABTBStructureActor 结构断裂"] --> Attach["UBTBDebrisSmoke::Attach"]
    Attach --> Tick["Tick: |点速度| → 发射率 · 预算比例分配"]
    Tick --> Batch["共享 ISM: 世界空间烟团、面向相机、自然变大淡出、逐团随机深浅"]
    End["源刚体销毁 / 停止物理"] --> Stop["移除发射源，已发射烟继续存活"]
    Stop --> Batch
    Batch --> Cleanup["粒子寿命到期 / Deinitialize → 清理"]
```

## 特效规格与制作

面向 UE 5.9 Win64 跟随及攻城镜头，一个世界共享最多 2048 烟团，每团 2 三角形；当前配置 100 团/秒、单团 1.8 秒。发射器不设寿命；点速度大小 70–800 cm/s 映射为 0–1 发射率，上升、下落、水平与斜向运动均发射，静止或低于门限不发烟，重新运动即恢复。每个烟团初始化时在 0.65–1.25 范围随机深浅，经 ISM 自定义数据 1 传入材质。所有源按总发射需求比例分配预算，避免部分源占满后周期性停发；保留 10% 淡出余量并沿移动线段插值。无额外碰撞、灯光或每粒子组件。

烟团直径 400 cm（初始 110 cm），可在 DA_GameVFX 调整速度门限、寿命、发射率、直径、深浅范围与预算。源文件为 `BTBBakeDebrisSmoke.cpp` 的确定性网格/材质配方，材质是项目原创程序化软烟轮廓，无外部贴图；自定义数据 0 为淡出、1 为深浅倍率，乘在 `SmokeColor` 上。真实 `SM_DebrisSmoke`、`M_DebrisSmoke` 可在 Editor 编辑；Bake 只做一次旧图升级与库存数值迁移，不覆盖已有手工参数。

本轮默认增强：驾驶舱爆炸 2→3.5，局部爆炸 0.7→1.4，炮口 1.25→2，激光口 1→1.5；炮弹迹 115×20→300×45 cm，激光宽 27→65 cm，持续 0.16→0.24 秒。伤害、射程与弹速不随视觉尺寸改变。

## 验证

记录见 [本轮验收](Migration/Results/2026-12-12-art-thrust-vfx.md)。构建、资产重载、规则/运行测试和画面检查分开记录。
