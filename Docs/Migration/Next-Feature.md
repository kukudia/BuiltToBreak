# 当前检查点

`34725ef3` 战间残骸回收的规则核心已落地：`BTB::Salvage::FInterwaveSweep` 按源的 4 s 扫描带、0.25 s 间隔、每次 6 组预算推进，遵守 10 s 碎片最短展示期，跳过带前方、友军、建筑与空组，带扫完且无待处理才收尾；`BTB.Salvage.InterwaveSweep` 1/1 通过。[本轮记录](Results/2026-12-06-interwave-sweep.md)

下一项是同一提交的入口与表现接线，按序：

1. 在 `ABTBSiegeStage` 的整备期枚举敌方残骸组，构造 `FInterwaveCandidate`（模块数、剩余展示期、场景归属、友军/建筑保护），每帧把 `RetireIds` 转成销毁；若 `SpawnWreckLoot` 已在击毁时给过掉落，回收阶段只销毁，避免二次投放。
2. 扫描活动期间让既有碎片计时让位（`OwnsRetirement`），扫描结束恢复。
3. 复刻扫描带与周界（UE 用 DrawDebug 或 Niagara）和三行 HUD 文案（波次、进度、已回收／保留组数），再接 `BTB.Editor.SiegeIslandBoundary` 同类的正式 Meridian 入口验收。

开工前确认源细节：`OwnsRetirement` 压制哪些旧计时、HUD 文案与颜色、回收粒子是否必需。`3dce3209` 剩余右键清空与格间拖动换位（详情行已接到统计面板），`5b1e61ef` 守方舰越界 `Scrap` 仍在待办。

`3dce3209` 的八格快捷栏已存部件与材质并通过 DX12 PIE，剩余部分见上。[材质热栏记录](Results/2026-12-06-hotbar-materials.md)

`416d7853` 结构材质与 `5b1e61ef` 攻城浮岛主体都已通过 DX12 PIE，材质断裂粒子与实际画面对照待做。[结构材质记录](Results/2026-12-06-structural-materials.md) · [攻城浮岛记录](Results/2026-12-06-siege-island.md)

[部件表制作](PartCatalogAuthoring.md) 已覆盖 UE 目录现有的主要数值。分散在各玩法模块的字段仍记在 B06。

`9fd98e39` 的探索炮击地形已接通。版本化差量、会话保留、建筑失撑、建筑工坊和流送已有对应代码。

`9576c820` / `c192279e` 的内置据点复制已通过正式工坊 DX12 PIE。据点生成和部署预览也通过正式工坊 DX12 PIE。下一项按序核对 `b5d6eb67`、`0895c794`、`eec9adcf` 至 `3056d41a` 的攻城规则、部署、修缮与波次奖励。

`eec9adcf` / `e8c3ba16` 的舰队战间修缮已接入 Meridian，DX12 PIE 通过。场景机库点选也已接入。模式、编辑入口和菜单已静态核对。

## 部件表制作已接入

Unity `25b5ce24` 增加了由 `Assets/Resources/BlockData/Blocks.csv` 生成部件 Prefab 字段的编辑器工作流。UE 已有 `Config/DesignParts.json` 及固定基线的导出工具。

从 Unity 表头、导入检查和固定基线的部件定义核对 UE 是否已有等价制作入口。若存在缺口，在 UE 项目内补齐可重复的表格导入与错误反馈，并验证部件 ID、构型重读及工坊部件栏从同一份目录取值。

[炮型迁移记录](Results/2026-12-05-turret-weapons.md)

`e69fc0e5` 预测算法已提交，当前工作区的正式调用链已接入并通过两项自动化，调用链仍依赖未提交炮塔改动。详见[实弹预测](Results/2026-12-06-projectile-lead.md)。`58d539b5` 基地工坊机库扩缩已通过 DX12 PIE。返航已有结算与修缮，自动停靠的推进、加速度与对准行为仍有差异。

`ffd6dc00` 的 F02 已补通用推进器对准与按需供电，并补入 B06 小型悬浮推进器。正式入口为主菜单 → 工坊 → 飞行部件，或选择 Finch 后开始探索。复测步骤见 [推进器迁移与验收](Results/2026-12-06-thrusters.md)。

推进器表现补齐：探索 F1 面板打开后可直接点选 Hover、Main、Universal；松键后主推和通用推进按共享 2.5/s 速率衰减。通用喷口的双喷焰对齐实际开口，渲染帧限速转向不等待物理步。两种悬浮推进器共用朝下模型。[素材与重烘焙](PartArt.md)

`58d539b5` 的 Meridian 前门返航、停靠与带电离库已通过 DX12 PIE；屋顶垂直出入和普通飞控交接已有代码。前门接触、完整离库交接、屋顶泊位以及失电待另行验证。

`80f5de7d` 的自动占地、取消部署退款和带碰撞的透明无阴影顶棚已接入。已核对据点生成的 64 米限制和自动占地的存档边界。下一项为 `8305d23c` 舰船局部路径回退，先从固定基线的敌舰入口确认多段遮挡的回退触发条件，再对照 UE 生产路径。[验收记录](Results/2026-12-06-free-building-and-undeploy.md)
