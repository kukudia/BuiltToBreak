# 共用战斗 HUD 核对

排期 `5548acf0`（[功能顺序](../Feature-Chronology.md) 原写作 `5548afc0`，按 Unity 仓库解析为 `5548acf0`，2026-11-17 `feat: share animated combat HUD across gameplay modes`）。本条是核对记录，没有新增 UE 代码。

## 源提交做了什么

Unity 把原先各自挂在探索与攻城场景里的 HUD 收成一份共享 Prefab（`Assets/Art/CombatHud/SharedCombatHud.prefab`）和 `CombatHudTheme`，并加入：

- `CombatHud.Bind(scene, camera, showBothTeams)` / `Unbind()`：显式绑定战场、镜头与关注舰，供 Main、Random5v5、Siege 等场景复用。
- 名牌对象池、按优先级排序、遮挡射线与屏幕矩形避让（`CombatNameplate`、`Project`）。
- 通知栈 `CombatNotifications`：`ShowPlayerKill` 累加击杀数，`ShowCombatKill`／`ShowDestruction` 推入被毁者、攻击者与详情。
- 面板与主题 `CombatHudPanels`、`CombatHudTheme`（含 Chakra Petch 字体、颜色与限频采样）。
- 精英波标记、焦点舰、双方阵营过滤等绑定状态。

源提交同时删除了场景内重复的 HUD 对象和旧制作脚本，属于 UI 组织与表现层的合并。

## UE 现状

UE 的探索与攻城已经共用同一个 `ABTBSiegeHUD` Actor：`DrawHUD` 以 `bExploring` 分支同一套状态文本、部件状态、推进器抽屉、名牌与战报。对照源提交的玩家可见能力：

| 源能力 | UE 对应 |
|---|---|
| 一份 HUD 驱动多模式 | `ABTBSiegeHUD` 同时服务探索与 Meridian 攻城 |
| 双方阵营过滤与关注舰 | 探索守卫/巡逻与攻城守军共用目标视图，F2 有阵营筛选与焦点舰 |
| 名牌池、遮挡与屏幕避让 | 动态名牌、耐久条、击毁移除；攻城与探索均已接入，见 `U01` 行 |
| 击杀/被毁通知 | `FBTBPlayerKillNotices` 与 `FBTBSiegeCombatNotice`，DX12 实战确认逐舰战报 |
| 耐久/状态面板与威胁标记 | 驾驶舱与全舰耐久、部件状态、屏外箭头与威胁定位框，见 `U01` 行 |
| 精英波标记 | 攻城 HUD 读取 `IsEliteWave()` 显示精英波 |

结论：`5548acf0` 没有带来 UE 尚缺的玩法规则或玩家操作，属于把 Unity 场景内 HUD 合并为共享资产的重构。按[功能顺序](../Feature-Chronology.md)第 2 条跳过纯内部重构，本条在行为层视为已覆盖。

## 未迁移的差异

- Unity 的共享 Prefab 动画、Chakra Petch 字体、颜色主题与面板动效没有逐像素搬入；UE 继续用自绘 Slate/Canvas HUD。这条与 `U01` 的“UMG 美术升级”一起跟踪，不单列为 `5548acf0` 缺口。
- `Bind(scene, camera, showBothTeams)` 对应的“同一 HUD 绑定任意战场与镜头”在 UE 由各模式控制器持有 HUD 实现，未做通用的 HUD 绑定 API；目前没有第二个消费方，暂不抽象。
- 未见新增自动化：本条为静态代码核对，没有运行测试，也没有新增 UE 行为可测。

## 后续

按时间线，`6e49aa8e` 的 Meridian 四机库示例和 `8a8be0ff` 的随机天气都已在 `B04`、`T01` 中有正式入口与证据，不再重复实现。下一个真正的代码缺口是 `03ac9ecc` 的舰队水平会车避让：源引入 RVO2/ORCA（含第三方 `Simulator`、`KdTree` 等约 2.9k 行）并由 `fbdb05a2` 默认启用，UE 的 `FlightPerception` 目前只有远近场减速与让行，没有互惠会车。移植前需要先决定是引入 ORCA 还是写等价简化规则，属于独立条目。
