# 2026-12-07 机库逐砖破坏、Ship Actions、自由镜头与索敌边界

本轮完成上一轮保留的机库破坏缺口，并把部署选择改成 Ship Actions 卡片 + 下拉框；同时调整攻城默认镜头、交战目标和敌方对核心的攻击频率。

## 1. 机库逐砖可毁、失撑脱落、战间补砖

- 每座机库的壳体砖块现在有独立耐久（600，等同源 metal 4 m³ × 150）、存活位图和相邻关系。砖块仍是 `InstancedStaticMesh`，但新增 **可见性碰撞批** `ShellCollision`：`QueryOnly`、只 Block `ECC_Visibility`，炮塔/实弹射线通过 `FHitResult::Item` 直接得到砖块索引，不需要按命中点反查。
- 旧五面大板继续作为**不可见的平滑物理碰撞代理**，只忽略 `ECC_Visibility`；这样舰船发射/返航仍走原来的平滑壳体，不会因砖缝卡住，而炮弹/LOS 会被逐砖碰撞拦截。
- 砖块中心在 1 m 网格上，按**面相邻**建图；最低层砖块作为地基锚点。任意砖块耐久归零后做一次 BFS，未被地基锚点连通的存活组整体脱落：砖块从可视/碰撞批中缩放为零，生成一个 `FShipBody::Subset` + `UBTBHullBody` 的物理碎片（复用现有刚体与碎片路径），20 s 后清理。
- 战间补砖并入基地维修：`GetBaseRepairQuote` 现在加上机库壳体报价（损失耐久 × 0.03 + 缺失砖块 × 部署每块币），`RepairBase` 扣费后调用 `RepairShell` 恢复所有砖块并销毁脱落碎片。
- 覆盖：`BTB.Editor.SiegeSceneHangar` 现在逐库校验 372/309/562 砖数、Opaque 材质、平滑碰撞代理、可见性碰撞批、真实射线命中 `Item`、单砖击毁、无失撑、基地维修报价与修复、拆掉全部地基后整壳失撑、修复后全部恢复。
- 性能取舍：相邻图只在构造时 O(n²) 建立（单库 198–562 块）；破坏时只做一次 O(n) BFS；死亡砖块用 `UpdateInstanceTransform` 零缩放而非重建批次；脱落碎片只在整组脱离时生成。

## 2. Ship Actions 卡片 + 下拉框

- 选中机库后仍保留机库预览镜头；右侧改为 `HANGAR n` / `REPLACE / HANGAR n` 卡片，包含：
  - `SHIP BLUEPRINT` 下拉按钮，显示当前构型/价格；展开后列出所有适配该机库的现有 Design（不适配显示 `[too large]`，当前项高亮）。
  - `模块数 / 价格`、替换时的 trade-in 与净支出。
  - `DEPLOY SHIP` / `CONFIRM REPLACEMENT`、`REPAIR SHIP`、`UNDEPLOY`、`CLOSE`。
- 下拉展开时卡片高度增加，操作按钮下移，避免和选项行重叠；选择后自动收起。
- `CanChangeHangarDesign` 现在允许在空机库、采集舰尚未初始化时更换构型；此前会被“先部署采集舰”条件挡住，导致下拉框点了不生效。
- 覆盖：`BTB.Editor.SiegeSceneHangar` 打开预览后展开 Ship Actions、选择另一个同价且适配的构型，断言机库构型索引已切换。

## 3. 攻城默认自由镜头

- `ReadBTBSiegeActions` 在无预览、无驾驶舰时自动进入自由镜头，不再需要按 V；V 切换已移除。
- 自由镜头默认显示光标；按住**右键**隐藏光标并进入 `GameOnly`，鼠标移动控制 yaw/pitch，WASD/QE 移动、滚轮调速；松开右键恢复光标和 `GameAndUI`，便于点击 Ship Actions 和 HUD。
- 机库预览仍覆盖镜头；取消/确认后回到自由镜头。TAB 仍可切换视角/舰船。
- 覆盖：`BTB.Editor.SiegeSceneHangar` 断言进入攻城后 `IsFreeSpectator()` 为真。

## 4. 索敌边界与命中伤害

- 索敌目标集合保持不变：守方炮塔只搜攻方**战舰**，攻方炮塔只搜守方**战舰**；攻方对基地的压制只瞄准**核心**。
- 建筑、基地模块、机库砖块和体素地形不进入目标候选，只在炮弹实际命中时受伤/破坏：
  - 新增 `ABTBSiegeStage::ApplySiegeImpact` 统一处理命中：战舰 → `ApplyTurretImpact`，基地 → `ApplyModuleDamage`，机库 → `ApplyShellHit`，地形 → `DamageTerrainSphere`。
  - 守方/攻方炮塔的命中回调在目标不是敌方战舰时调用该函数；友方舰船仍只挡弹不受伤。
- 敌方对核心攻击欲望暂时降低：新增 `AttackerBaseAttackIntervalScale = 2.5`，攻方核心压制间隔从 2 s 变为 5 s；战舰之间的炮塔交火不受影响。

## 验证

- 构建：`BuiltToBreakEditor Win64 Development` 成功（仅既有 `BTBPlayableGameMode.cpp` double→float 警告）。
- `BTB.Editor.SiegeSceneHangar`：通过（砖数、材质、代理碰撞、可见性 Item 命中、单砖击毁、维修报价/恢复、失撑脱落、Ship Actions 下拉选择、默认自由镜头）。
- `BTB.Editor.WorldEntry`、`BTB.Editor.SiegeInterwaveSweep`、`BTB.Editor.SiegeFleetRefit`：通过。
- 全量 `BTB`：**97/97 通过**（`Saved/Logs/Chronology-FullSuite-H.log`；G 轮已先通过 97/97）。
- Meridian 攻城烟测：PASS（4 机库/2 可用、两舰部署、两波、返航结算），截图 `LocalArtifacts/Siege/free-camera.png`；工坊烟测此前 PASS。

## 仍待验收

- 砖块被击毁后的**舰船穿越洞口**尚未实现：平滑物理代理仍覆盖整面墙，因此炮弹/LOS 能过洞，舰船仍会被旧代理挡住。若要保持 Unity 的“炸开墙后可飞入”，需要把平滑代理按砖块动态切分或改为逐砖物理碰撞并重新验证发射/返航。
- 砖块没有受伤材质/裂纹状态，只有存活/消失；修复为整体恢复。
- 基地维修是战间手动操作（HUD Repair Base），不是自动补砖。
- 自由镜头的右键隐藏光标未做自动化模拟（模拟输入不改变 `IsInputKeyDown`），需实机确认手感。
- 敌方核心压制间隔 2.5× 是临时值，可在 `BTBSiegeStage` 上继续调整。
