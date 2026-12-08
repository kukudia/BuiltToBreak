# 从工坊到出击、返航与重读的验收记录

当前开发优先级见 [HY-Sandbox 主线功能顺序](Feature-Chronology.md)。以下顺序记录这一轮验收的玩家操作链。

本轮目标是让玩家用自己编辑过的构型完成一次出击，并在返航后看到可继续使用的成果。UE 已有装配、供电、飞行、战损、断裂和回收的运行基础。后续底层开发由具体玩法缺陷、数据错误或实测预算超标触发。现有 P3 灰盒性能门槛继续保留，正式关卡、材质和特效接入后再以实际负载复测。

行为依据是 HY-Sandbox 提交 `a07efb538dd96963cad2bf084ca840326cdeeade` 的正式入口、场景和存档样本。每段流程记录初始状态、操作、可见反馈和落盘结果。UE 验收在实际 checkout 从菜单起步。自动化覆盖数据和入口，键鼠手感、镜头与画面使用两端同样的操作顺序单独验收。每个落地项回填 [ParityMatrix](ParityMatrix.csv)。

| 顺序 | 玩家流程 | 验收结果 |
|---|---|---|
| 1 | 从主菜单选带货的工坊构型，进入 Meridian 部署，结算后重新部署 | 货物按原部件 ID 恢复，合法存量在两次部署一致。损坏存档时显示原因、保留会话，修复文件后可重试。 |
| 2 | 在工坊编辑连接器和部件，保存后用同一构型出击 | 对照 Unity 的自动朝向、轴拖拽、构型预览和自动保存。进入玩法后核对部件 ID、连接关系和实际飞行表现。 |
| 3 | 用该构型完成战损、拾取、返航和重读 | 同一货舱的新旧货物都能重读，重复结算不增加货物。核对断裂、失电、返航和失败恢复。 |
| 4 | 比对探索与攻城中构型的实际用途 | 先核对可选基地、返航控制、玩家建筑和据点回收，再按玩家可完成的流程安排开发。 |

## 首个开发项 R01

Unity 的 `BlueprintBlockFactory` 读取部件的 `cargo` 后调用 `CargoHold.RestoreContents`。UE 之前可以写回这些数组，却在 Meridian 部署时只创建空货舱。下一次存活离场可能把空货舱覆盖回同一构型。首项接通已有的 `FCargoHold::Restore`，沿用货舱类型与容量规则、部件 ID 和存档格式。

源仓库定位为 `Assets/Scripts/Features/Building/BlueprintLoading/BlueprintBlockFactory.cs` 和 `Assets/Scripts/Features/Salvage/Cargo/CargoHold.cs`。三类货舱的 Prefab 容量分别为特殊部件 8、金币 100、科技 100，与 Meridian 当前设置一致。此轮验证使用可解析且未超出容量的货物。

用唯一命名的 `SalvageFinch` 工坊副本预置金币。从正式菜单选择该构型，经 HUD 部署并检查货量。进入战斗后破坏副本文件，验证退出失败且会话和文件均保留。恢复该副本后重试结算，按 ID 重读货量，再从主菜单进入 Meridian 重新部署。原版和随包样本均只读。新增拾取、自由飞行母舰、据点回收与两端人工操作对照留在后续验收。

实现入口和运行时流程见 [UE 开发说明](../../DEVELOPMENT-UE.md#正式入口与构型货舱往返)。

### 2026-12-04 验收

在 `D:/git_projects/UE/BuiltToBreak` 使用 UE 5.9 CL 60738873 执行 `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`。Editor 构建成功，58/58 项自动化通过。NullRHI PIE 中的 `BTB.Editor.WorldEntry` 验证了两次部署各恢复 17 枚金币、按原 ID 重读、损坏文件保持原样与修复后重试。日志位于 `Saved/Logs/CI-e8f3813c-d19e-4c24-b85c-2a849c75c112.log`。

`node Tools/Migration/verify-finch.mjs D:/git_projects/Unity/HY-Sandbox` 通过 95 条源记录与 15 个部件类型对照。Unity 侧货舱依据来自固定提交的装配源码与 Prefab 实配，本轮未启动 Unity Play Mode。UE 端未重测打包、画面、键鼠手感或性能。

## 工坊连接器和轴拖拽

基线的 `BuildPreview.Poll` 选悬停部件最近可用的连接点；`BuildPlacementGeometry.GetSurfaceRotation` 在开启设置时仅旋转存在受限连接面的可旋转部件；`BuildManipulation` 在松开左键时保存并记录撤销。Unity `Assets/Scenes/Build.unity` 的网格为 1 m，飞船建造范围为 15 m，源设置默认关闭自动朝向。UE 从基线 Prefab 导出 `autoOrient` 标志，沿用装配的连接点数据；连接点占用用 UE 工坊格位判定。

从主菜单进入 Build Workshop。放一块 1×1×1，选 Turret，瞄准侧面，比较开关 `T` 前后的预览。放置后切 Move，选中部件向外拖一格并松手；按 Ctrl+Z，重新打开同一构型验证部件回到原连接位置。切 Rotate 验证环拖拽、松手和 Esc 取消；拖进占用格时最多提交最后一个有效候选。UE 拖拽期间显示 Ghost，Unity 直接移动部件。UE 的 Shift+拖动在松手时复制一次，Unity 可以在拖动中连续复制。

在当前 checkout 使用 UE 5.9 CL 60738873 运行 `Tools/CI/verify.ps1`，Editor 构建和 59 项自动化全部通过。新增 `BTB.Build.ConnectorEdit` 验证关闭/开启朝向、拖动候选与碰撞拒绝、一次撤销、按原 ID 重读以及装配图的一条连接边；原有 `BTB.Editor.WorkshopEntry` 覆盖主菜单和直接打开工坊的 PIE 入口。原始日志为 `Saved/Logs/CI-b6af7677-73b1-44f0-9309-db136f058b22.log`。目录导出 `--check` 与 Finch 源数据校验通过。

仍需核对构型库预览、同一编辑样本从菜单出击后的飞行表现，以及两端鼠标手感和画面。本轮未重新打包。

## 主菜单预览与工坊构型出击

HY-Sandbox 的 MenuBlueprintPreview 在选择构型时更新独立正交相机中的静态模型。UE 主菜单从选中项的完整路径读取存档，按部件尺寸、位置和旋转绘制正交轮廓；探索、攻城和飞行试炼使用同一路径。读取失败会清空预览并禁用这三个入口。

BTB.Editor.WorldEntry 从正式菜单进入工坊，打开与工坊网格对齐的隔离 SalvageFinch 副本，旋转金币货舱 90° 并自动保存。返回正式菜单后从真实下拉框选回同一文件，检查 95 个预览部件并启动探索；随后断言原部件 ID、保存的旋转、装配连接和生产飞控的输入帧。半格偏移应用于整个副本，保留相对位置，原样本保持只读。探索断裂、Meridian 货舱恢复与写回失败重试仍受同一测试覆盖。

2026-12-04 在当前 checkout 执行 ./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'，UE 5.9 CL 60738873 Editor 构建成功，59/59 项自动化通过。原始日志：Saved/Logs/CI-a4b1e18e-9e8c-4a9e-b3df-2194c835d864.log。NullRHI PIE 验证了入口和数据。画面验收时，分别切换随包 Finch 和工坊副本，检查轮廓是否随选项变化且完整居中，然后启动探索。工坊库内预览、真人键鼠操作、两端飞行表现和打包仍待验收。

## Meridian 连续波次回收与重读

每波返航都写回该波货舱。断裂重建供电时，按原部件索引在当前载具查找节点。脱离船体的货舱不计入 HUD 和返航写盘。保存失败时，HUD 显示原因并保留会话，恢复文件后可按 N 或 Esc 重试离场。

Unity 基线的 LootDrop Prefab 配置为 100 米吸附距离和 12 米/秒吸附速度，与本轮验证的 UE 金币吸附路径一致。Unity 的 CargoPersistence 按部件 ID 保存有有效驾驶舱的玩家货舱，MainUIPanels.PlayEnd 在保存失败时保留会话。

复现从正式菜单选已编辑的 SalvageFinch 副本，进入探索后按 M 进入 Meridian，通过 HUD 部署并开启波次。初始货舱有 17 枚金币。PIE 测试把正常生成的敌舰移入回收距离并经武器伤害击毁，限制掉落数量并关闭特殊部件的随机掉落。入仓、归队与保存沿用生产流程。两波各新增金币，各归队结算一次。测试按原货舱 ID 重读两次，然后损坏隔离存档，验证离场受阻、修复后重试，再从主菜单部署检查货舱数量。重复写盘和重读保持最终数量。

2026-12-04 在当前 checkout 使用 UE 5.9 CL 60738873 执行 ./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'。Editor 构建和 59 项自动化全部通过，包含 NullRHI PIE 的 BTB.Editor.WorldEntry。原始日志为 Saved/Logs/CI-bf18d36a-b49c-438f-b3b9-01a2c05efbbe.log。本轮未运行 Unity Play Mode、手动攻城或打包。自由飞行和据点回收、脱离船体的货舱向世界释放货物仍待对照。

## 工坊构型库预览

从正式菜单打开工坊，进入 LIBRARY 并点选存档时，先显示基于保存位姿的正交轮廓与部件数，当前编辑目标保持不变。按 OPEN SELECTED 才打开；Esc 可关闭库。不可读文件禁用打开，空构型沿用原有工坊读取规则。轮廓组件复用主菜单实现，选档和打开使用同一种构型及库路径。

2026-12-04，UE 5.9 CL 60738873 的 Editor 构建与 59/59 项 NullRHI 自动化通过。BTB.Editor.WorldEntry 通过正式工坊的按钮和列表选中隔离副本、检查 95 部件且当前目标不变，确认打开后继续验证编辑、出击和返航。日志：Saved/Logs/CI-d51baba8-5f89-4500-91fa-1a2ac7c16d45.log。实际轮廓画面、真人键鼠、坏档和空档的 UI 操作未单独跑。后续缺口见 [待移植功能总表](Feature-Backlog.md)。
