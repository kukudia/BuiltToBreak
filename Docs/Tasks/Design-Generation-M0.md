# BuiltToBreak · Design 程序化生成 M0

**建议：先做一条有界、可复现的 Vehicle 生成链路。** 生成器负责提出布局和搜索备选；放置、连接、供电、飞行分别由现有系统判定。首版不做任意造型搜索，也不把 Building、Base 或 AI 评分提前抽象进去。

**基线。** 我对照了[任务文档](https://github.com/kukudia/BuiltToBreak/blob/f5f9f2c2bdd52c90cfa61d2a8f795677953128f6/Docs/Tasks/Design-Generation.md)与 PR #9 合并后的主线 `f5f9f2c`。你本地 `~/Desktop/BuiltToBreak/` 已在 `codex/design-generation`，工作树干净，HEAD 与 GitHub 主线相同；本机也装有项目指定的 UE 5.9.0 / CL 61469031。这轮只做了源码评审，未切分支、改文件或运行 UE。

## 1. 参数与三档目标

核心请求保留 `Class`、`Seed`、`TurretCount`。名称和输出路径由入口处理，不参与布局随机性。炮塔数允许 0，非零必须装足；放不下或供不上电就明确报错，不自动降档或减配。

- **Light**：短紧凑船体，功能件尽量靠近重心。
- **Medium**：延长中轴，增加可用安装面。
- **Heavy**：在长船体上拓宽承载面，分散悬浮支点和供电覆盖。

档位集中定义**船体占格目标、布局偏好和搜索预算**，不定义任何部件尺寸或推力。M1 用当前目录跑通后再定具体区间；M2 用相同 Seed 和炮塔数证明三档船体有效占格递增，并报告外廓、质量和推进余量。搜索上限是确定性的尝试次数，用尽时单列为「搜索预算耗尽」，不宣称目录数学上无解。

## 2. 从目录发现部件，用已有规则拼装

每次从传入的 `FDesignCatalog` 重建候选：按 `bCockpit`、`bTurret`、`Hover`、`Thrust.Kind`、`Power.Role` 分组，排除专用机库和核心件。承载件按可连接、可承载的几何能力筛选，不猜 ID 或资产名；M1 沿用默认材料，不新增资产标签。

从驾驶舱起，按连接点和法线提出四分之一圈旋转的候选位姿；用真实占格吸附，先搭可扩展的骨架，再布置悬浮和前进推进、炮塔以及发电/中继。先尝试靠近重心的平衡布局，放置或覆盖失败就有限回退。**吸附后必须用 `FBlockGraph` 确认实连**，不能把贴面当连通；悬浮控制器和推进器还需有运行时可绑定的电节点。

[现有 `FBuildSession`](https://github.com/kukudia/BuiltToBreak/blob/f5f9f2c2bdd52c90cfa61d2a8f795677953128f6/Source/BTBRuntime/Private/Build/BuildGrid.cpp#L185-L257) 的 `Place` 会随机生成实例 ID，`ImportDesign` 又不做逐件防重叠。因此建议给共享放置路径加一个可传入稳定 ID 的入口，人工放置行为保持不变；用干净 Session 的真实 `Place` 重放生成位姿作为独立测试。最终调用 `FShipBody`、`FBlockGraph`、`FPowerNetwork`：只有一个驾驶舱、一个连通分量，且将所有 Load 置为请求状态后**逐节点**查满供。总发电量够不代表中继覆盖够，纸面推重比也只用于筛选。

## 3. 两个入口，一个核心；只在成功后发布

依赖保持 `BuiltToBreak → BTBDesignGenerator → BTBRuntime`。命令行从 `DT_PartStats` 解析当前目录；正式工坊由 `Widget → Controller` 传参和读取 `Workshop->GetCatalog()`。核心只返回普通 v1 `FDesignDocument` 和报告，不读盘、不写盘。

工坊只对 **Design / Enemy** 开放。用候选 Session 预导入，走 `FBuildLibrary` 的**只创建、不覆盖**发布，成功后再切换目标并更新选择与镜头。不能直接串 `NewTarget → Save`：[`NewTarget` 会先写空占位](https://github.com/kukudia/BuiltToBreak/blob/f5f9f2c2bdd52c90cfa61d2a8f795677953128f6/Source/BTBRuntime/Private/Build/BuildWorkshop.cpp#L263-L350)，而 [`FDesignStore` 在 Windows 可安全替换已有文件](https://github.com/kukudia/BuiltToBreak/blob/f5f9f2c2bdd52c90cfa61d2a8f795677953128f6/Source/BTBRuntime/Private/Design/DesignStore.cpp#L471-L493)，不等于新建时绝不覆盖。应复用现有 v1 序列化，把“不覆盖”落实到最终发布一步；保存失败、撞名或预导入失败时，旧文件、当前 Design、选择和镜头均不动。CLI 同样默认不覆盖，失败返回非零退出码。

候选先按稳定键排序，再用局部 Seed 随机源选择；实例 ID 由 Seed 和接受顺序稳定派生。目录指纹按 Part ID 排序、编码参与生成/校验的字段，**保留部件内连接点顺序**，因为[拓扑匹配](https://github.com/kukudia/BuiltToBreak/blob/f5f9f2c2bdd52c90cfa61d2a8f795677953128f6/Source/BTBRuntime/Private/Design/DesignTopology.cpp#L44-L63)会取第一个合适点。独立报告含请求、报告/生成器版本、目录指纹、失败阶段与原因、占格与质量、炮塔数、供需及最差负载、悬浮和推进指标。未来评测可固定生成器版本与目录快照；报告不进 Design，也不把静态筛选写成飞行通过。

## 4. 后续验收

- **M1｜单档 CLI**：先以 Medium 跑通生成、存读与放置重放。两个独立进程用相同输入，另将合成目录重排，比较 Design 字节及目录指纹；改一个相关字段，指纹必须变。
- **M2｜三档与真实飞行**：测数值、非单位占格和连接点变化、新 ID 替换、能力缺失、炮塔数量和失败不落盘。参考 [`DemoFleetTest`](https://github.com/kukudia/BuiltToBreak/blob/f5f9f2c2bdd52c90cfa61d2a8f795677953128f6/Source/BuiltToBreak/Private/Sim/Tests/DemoFleetTest.cpp#L23-L133)，用三档生成文件在真实地图初始化并验证起飞、供电、姿态和实际前向位移；松开升降后还要观察一段时间的实际高度，不能只读锁高目标值。
- **M3｜正式工坊**：从真实面板生成并继续编辑、保存、重开；测撞名、非法参数和保存失败，确认旧文件字节及当前状态不变。用隔离 `UserDir` 做中英文、输入焦点、1280×720 检查。Mac 可以先跑开发验证；项目的 Win64/DX12 完整验证单独记录，不能用 Mac smoke test 代替。**M3 完成才算 Vehicle 阶段交付。**

**评审门槛与下一步。** M0 待评审，不包含实现。现有本地任务分支保持不变；方案确认后，从届时最新的 `origin/main` 另开实现分支，例如 `codex/design-generation-vehicle`，先做 M1。
