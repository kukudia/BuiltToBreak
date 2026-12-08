# UE 移植准备

当前基线以 HY-Sandbox 的 `a07efb538dd96963cad2bf084ca840326cdeeade` 为准。Unity 仍独立开发。升级参考版本时同步复查用例、构型和性能证据。

| 文件 | 用途 |
|---|---|
| [P0-Runbook.md](P0-Runbook.md) | 构建、引擎复现、P0 夹具参数和验证口径 |
| [ParityMatrix.csv](ParityMatrix.csv) | Unity 行为的源码、样本、验收点及 UE 迁移状态 |
| [HY-Sandbox 主线功能顺序](Feature-Chronology.md) | 当前开工顺序、源提交和筛选规则 |
| [待移植功能总表](Feature-Backlog.md) | 固定 Unity 基线下的功能缺口、内容差异与验收条件 |
| [正式入口与烟测覆盖核对](Production-Smoke-Audit.md) | 对照正式路径、测试专用编排和待接入能力 |
| [内部试玩版验收](Results/2026-12-08-internal-playtest.md) | 当前门禁、Win64 打包验证及实机操作步骤 |
| [工坊至返航验收记录](Gameplay-Parity-Next.md) | 工坊、出击、返航和重读的既有实现和验收 |
| [Exploration.md](Exploration.md) | 正式探索入口、可编辑关卡、基础资产与流送函数图 |
| [DesignFormat.md](DesignFormat.md) | 构型命名、兼容字段、数据单位和两端导入验收 |
| [Fixtures/Finch.design.json](Fixtures/Finch.design.json) | 95 部件构型样本 |
| [PartArt.md](PartArt.md) | Unity 同款主网格、工坊图标与本地重烘焙 |
| [AssetManifest.csv](AssetManifest.csv) | Finch 的 15 个部件引用、尺寸、直接网格来源和导入状态 |
| [DecisionLog.md](DecisionLog.md) | 本次落实的命名、基准与兼容决策 |
| [P1-Status.md](P1-Status.md) | P1 出口逐项证据、ParityMatrix 剩余项与阶段边界 |
| [P2-Status.md](P2-Status.md) | P2 出口逐项证据、完成度与剩余项 |
| [P3-Status.md](P3-Status.md) | P3 规则核心进度、P3 ParityMatrix 行状态与剩余 |
| [Tools.md](Tools.md) | P2 工具、P3 攻城/回收/世界/天气/模式/L1/长稳/音频入口与限制 |
| [P2 验收归档](Results/2026-12-03-p2/index.md) | 20 舰、大舰加载、M10/M11、四项工具、demo 的原始数据 |
| [P3 规则核心归档](Results/2026-12-03-p3-rules/index.md) | 42 项自动化、Finch 净空、机库与波次实测 |
| [P3 回收归档](Results/2026-12-03-p3-salvage/index.md) | 53 项自动化、货舱/残骸/采集机/返航写盘的原始数据 |
| [P3 世界归档](Results/2026-12-03-p3-world/index.md) | 53 项自动化、49 列流送、边防护卫与地形编辑的原始数据 |
| [P3 天气归档](Results/2026-12-03-p3-weather/index.md) | 53 项自动化、强制流星/龙卷、预警与清理的原始数据 |
| [P3 模式归档](Results/2026-12-03-p3-mode/index.md) | 53 项自动化、探索↔攻城切换、旧场景释放与返回的原始数据 |
| [P3 L1 归档](Results/2026-12-03-p3-l1/index.md) | 40 舰 3×60 s、边际成本、L1 判定与趋势工具 |
| [P3 断裂归档](Results/2026-12-03-p3-fracture/index.md) | 16 舰同帧断裂的耗时、碎片与对象增量 |
| [P3 长稳归档](Results/2026-12-03-p3-soak/index.md) | 15 分钟 soak 的内存/显存/对象趋势 |
| [P3 音频归档](Results/2026-12-03-p3-audio/index.md) | 60 s 持续事件的 voice/丢弃、提交与音频线程耗时 |
| [P3 M9 归档](Results/2026-12-03-p3-m9/index.md) | 统计模式滞回、时间跳跃与全步进一致性 |
| [P3 M9 世界归档](Results/2026-12-03-p3-m9-world/index.md) | 探索世界 4 舰真实巡逻的抽象与恢复 |
| [设计库、机库与交火](Results/2026-12-07-design-hangar-deploy-combat.md) | 211 个旧出击副本归档、Meridian 模块砖壳体、部署构型列表/波次计时、4 探针索敌与探索 Debug 抽屉 |
| [机库破坏与 Ship Actions](Results/2026-12-07-hangar-destruction-ship-actions.md) | 逐砖耐久/失撑碎片/战间补砖、Ship Actions 下拉框、默认自由镜头与索敌边界 |
| [右键镜头、单击与友方 AI](Results/2026-12-07-camera-ai-single-click.md) | 工坊/攻城右键隐藏光标与视角、单击接管、预览换型、友方模拟输入 AI 与 Win64 打包 |
| [P3 Parity 归档](Results/2026-12-03-p3-parity/index.md) | 22/22 行覆盖、9/9 P3 证据与 CI 门禁 |
| [建造工坊复验](Results/2026-12-04-build-workshop/acceptance.md) | 两条 PIE 入口、旧存档导入往返、DX12 工坊冒烟及保真缺口 |
| [L_BuildWorkshop](../../Content/BTB/Maps/L_BuildWorkshop.umap) | 建造工坊地图（BTBBakeWorkshop 生成） |
| [SalvageFinch.design.json](Fixtures/SalvageFinch.design.json) | 回收冒烟用 95 部件构型（2 特殊仓、1 金币仓、1 采集机容器） |
| [HeavyFinch.design.json](Fixtures/HeavyFinch.design.json) | 1,129 部件大舰加载夹具 |
| [MeridianHangars.json](Fixtures/MeridianHangars.json) | Meridian 基地 4 个机库的尺寸/入口样板 |

在 UE 仓库根目录运行 `node Tools/Migration/verify-finch.mjs`。提供 Unity 仓库路径可额外执行源提交比对。

验收截图、视频和原始抓帧写入 gitignored 的 `LocalArtifacts/P2/`，不进入仓库；仓库只保留 JSON/CSV 等文本证据与复现脚本。

基准实施、实际数据、资产清权和引擎导入结果按文件内的验收条件登记。阶段状态以实测记录为准。
