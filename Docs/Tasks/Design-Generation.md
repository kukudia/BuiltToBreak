# 任务：Design 程序化生成

**类型**：新成员独立项目 · C++ / Unreal Engine 5.9  
**首阶段**：Vehicle  
**后续阶段**：Building、Base  
**首阶段必须接入**：本地命令、BuildWorkshop
**AI 相关**：首阶段提供自动化入口和版本化报告；场景与评级在后续独立层实现

## 一句话目标

给生成器一组参数，它读取**当前**的 Part Catalog，按照和人工在工坊搭建相同的几何、连接和玩法规则，组成一个可以保存、加载、供电和飞行的载具 Design。它不生成模型或关卡，也不另造一种设计格式。

它同时服务两个场景：

1. **人**在 BuildWorkshop 里填写参数，生成一份新的、可以继续手工编辑的 Design。
2. **自动化 / AI 代理**不打开界面，从命令行调用同一个生成器并读取结构化结果。

Vehicle 评审通过后再分别加入 Building 和 Base。Vehicle 的验收还包括工坊接入；只有命令行工具不算完成。

## 完成后的入口

本地命令，不打开 Editor 界面：

```powershell
& 'D:\Epic Installs\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' `
  'D:\git_projects\UE\BuiltToBreak\BuiltToBreak.uproject' `
  -run=BTBGenerateDesign -Kind=Vehicle -Class=Medium -Seed=42 -TurretCount=2 `
  -Name=GeneratedMedium -Output='Saved/DesignGeneration/GeneratedMedium.design.json' `
  -unattended -nosplash -NullRHI
```

工坊入口：

- 打开 BuildWorkshop，切到 **Design** 或 **Enemy** 页签。
- 打开生成面板，填写 `Class`、`Seed`、`TurretCount` 和 Design 名称，点击生成。
- 生成成功后，新的 Design 已保存到对应的设计库，并在工坊中打开，可以继续用现有的选件、移动、旋转、删除、保存和撤销流程编辑。

命令名、面板布局和日志格式可以按实现调整，但两条入口必须调用同一个核心生成入口和同一套校验。

## 第一阶段参数

请求至少要能控制这三项：

| 参数 | 含义 |
|---|---|
| `Seed` | 同参数下决定布局变化；同一组参数必须可重复得到同一份 Design |
| `Class` | `Light` / `Medium` / `Heavy`，控制船体规模和相应的动力余量 |
| `TurretCount` | 指定要装多少座炮塔；生成器负责为它们留位置并配足电力，不能悄悄少放 |

`Name` / 输出路径用于命名和落盘。参数先做显式校验；当前目录无法满足请求时，生成器应清楚说明缺什么能力或为什么放不下，而不是修改请求或退回写死的部件。

三档的具体尺寸、质量或结构策略由实现决定，但要：

- 只出现一次，有名字、有注释，写进使用说明；
- 测试证明三档结果确实有可测量的规模差异，不是只换 Seed；
- 这些是**生成目标**，不是 Part 参数的副本。

## 开工前先读

| 位置 | 需要确认的事 |
|---|---|
| [AGENTS.md](../../AGENTS.md)、[DEVELOPMENT-UE.md](../../DEVELOPMENT-UE.md)、[BuiltToBreak-Onboarding.md](../BuiltToBreak-Onboarding.md) | 项目约定、验证命令、当前架构和本地环境 |
| [DesignFormat.md](../Migration/DesignFormat.md) | Design 的 v1 数据格式、单位和坐标约定 |
| [PartCatalogAuthoring.md](../Migration/PartCatalogAuthoring.md) | Part Catalog 的真实来源和编辑方式 |
| [DesignStore.h](../../Source/BTBRuntime/Public/Design/DesignStore.h)、[PartCatalogTypes.h](../../Source/BTBRuntime/Public/Design/Parts/PartCatalogTypes.h)、[PartCatalogAsset.h](../../Source/BTBRuntime/Public/Design/Parts/PartCatalogAsset.h) | 生成结果长什么样，当前目录暴露了哪些能力 |
| [BuildGrid.h](../../Source/BTBRuntime/Public/Build/BuildGrid.h)、[BuildWorkshop.h](../../Source/BTBRuntime/Public/Build/BuildWorkshop.h) | 人工放置的网格、旋转、占用、材料和目标流程 |
| [DesignTopology.h](../../Source/BTBRuntime/Public/Design/DesignTopology.h) | 连接点图和连通分量 |
| [PowerNetwork.h](../../Source/BTBRuntime/Public/Power/PowerNetwork.h) | 供电范围和满载分配 |
| [ShipAssembly.h](../../Source/BTBRuntime/Public/Assembly/ShipAssembly.h)、[BTBVehicle.cpp](../../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp) | 质量、推进器、悬浮控制器和载具初始化的真实要求 |
| [DemoFleetTest.cpp](../../Source/BuiltToBreak/Private/Sim/Tests/DemoFleetTest.cpp) | 随包载具怎样算“能飞” |
| [BTBBuildWidget.h](../../Source/BuiltToBreak/Public/UI/BTBBuildWidget.h)、[BTBBuildWidget.cpp](../../Source/BuiltToBreak/Private/UI/BTBBuildWidget.cpp)、[BTBBuildPlayerController.cpp](../../Source/BuiltToBreak/Private/Build/BTBBuildPlayerController.cpp) | 工坊界面、意图广播和控制器流程归属 |
| [OutpostBaseDesigner.cpp](../../Source/BTBRuntime/Private/Build/Outposts/OutpostBaseDesigner.cpp)、[BTBOutpostExamplesTest.cpp](../../Source/BuiltToBreak/Private/Build/Editor/BTBOutpostExamplesTest.cpp) | 现有的程序化建筑入口，以及“通过正式工坊面板验证”的测试方式 |
| [BuiltToBreak-UE-Technical-Route.md](../BuiltToBreak-UE-Technical-Route.md)、[BuiltToBreak-Collaboration-Standards.md](../BuiltToBreak-Collaboration-Standards.md) | 未来 AI/回放输入约束和 AI 辅助开发规则 |
| [StructureSupport.h](../../Source/BTBRuntime/Public/Build/StructureSupport.h)、[BaseDesign.cpp](../../Source/BTBRuntime/Private/Siege/BaseDesign.cpp) | 后续 Building / Base 阶段要接入的现有规则，先不用实现 |

[Tools/Design](../../Tools/Design) 里的 Python 生成器只用来参考示例的构成和验收标准。它们内嵌了部件表、尺寸和固定坐标，不能作为新实现的基础，也不要把那些常量翻译成 C++。

`OutpostBaseDesigner.cpp` 里的 `GenerateOutpostForEnemy` 是现有的 Building 生成入口，它按固定 `UnityPath` 取部件。Building 阶段必须复用或整合它，不能只是再加一套并行的生成逻辑。

## 代码边界

新建 `Source/BTBDesignGenerator/`，作为与 `BTBRuntime` 同级的 Runtime 纯逻辑模块：

- 生成逻辑只依赖 `BTBRuntime` 和引擎基础模块，不依赖 `UnrealEd`、`BuiltToBreak` 或任何界面。
- 核心入口接收调用者传入的 `const Design::FDesignCatalog&`。不要在生成器内部偷偷加载全局目录；本地命令和工坊各自取得当前目录再传进来。这样才能测试“目录变了会怎样”。
- 输入是请求，输出是 `Design::FDesignDocument`、结构化结果报告和失败原因。不要自己拼 Design JSON，不要做第二套坐标转换、碰撞、拓扑或供电判断。
- 本地命令入口放在 `Source/BuiltToBreak/Private/Design/Editor/`，通过 `LoadPartCatalog` 取得目录、调用新模块，再用 `FDesignStore::Save` 落盘。
- 工坊入口通过 BuildWorkshop 现有的界面、控制器和库流程接入；不要从控件直接写文件或改构型会话。图见下方。
- 把新模块加入 `BuiltToBreak.uproject`，并让 `BuiltToBreak` 依赖它。依赖方向保持 `BuiltToBreak → BTBDesignGenerator → BTBRuntime`，不要让 `BTBRuntime` 反向依赖生成模块。
- 如果工坊现有公共入口不能保证“生成失败不影响当前 Design”，就在 `FBuildWorkshop` 加一个不依赖生成模块的通用导入/切换入口，并给它写测试；不要把生成逻辑塞回 `BTBRuntime`。
- 如果发现某条规则应该是人工和生成共用的，就放在它真正该在的现有模块里，让两边调用同一实现；不要为了生成器复制一份。
- 第一阶段不新增目录字段，不把生成器私有的参数、版本号或评测信息塞进 Design JSON。生成结果就是普通的 v1 Design；生成器版本、目录指纹和指标放在单独的结果报告里。
- 不实现 AI 行为，不实现场景评级层。生成器只产出 Design 和可核对的报告，供未来的评测层使用；不要把评分规则塞进生成模块。

目标入口关系：

```mermaid
flowchart LR
    Cmd["命令行 / AI 自动化"] --> Core["BTBDesignGenerator"]
    UI["BuildWorkshop 生成面板"] --> Ctrl["BuildPlayerController"] --> Core
    Catalog["当前 Part Catalog"] --> Core
    Core --> Result["FDesignDocument + 生成报告"]
    Result --> Store["FDesignStore / FBuildLibrary 保存"]
    Result --> Open["FBuildWorkshop 切换并打开"]
    Report["生成报告"] -.-> Future["未来的 AI 场景与评级层"]
```

## 必须遵守的行为

### 1. Part Catalog 是唯一的数值来源

以下内容全部在生成时从传入的目录读取：

- 尺寸和占格：`GridSizeCells`，1 格 = 100 cm；
- 质量、耐久和碰撞：`MassKg`、`MaxDurability`、`Collision`；
- 功能能力：`bCockpit`、`bTurret`、`bHangar`、`bBaseCore`、`Power`、`Thrust`、`Hover`；
- 连接：`Connection` 的连接点位置和法线；
- 供电输出、范围、连接范围和负载需求；推进器类型、推力和变化率。

不要按 Part ID、资产名、`UnityPath` 或 `ResourcePath` 判断“这是发电机 / 推进器 / 装甲”，除非那是明确有意、稳定的部件身份。Vehicle 阶段优先按能力字段选择。新部件只要具备对应能力，就应该自动进入候选；是否能被选中由生成策略和目录中的当前数值决定。

不要把这些值复制进测试期望、类成员默认值或注释中的“当前数值”。测试也要能从被修改的目录算出期望。

### 2. 和人工搭建使用同一套规则

- 使用 `FBuildGeometry` 的 1 m 网格、四分之一圈旋转、吸附和严格重叠判断。不要另写近似碰撞或缩放比例。
- 非机库 Vehicle 部件的尺寸必须等于目录中的 `GridSizeCells`，不能在生成的实例上改大或改小。材料如果使用，必须遵守现有 `SupportsStructuralMaterial` 规则。
- Vehicle 至少满足：恰好一个驾驶舱；所有部件通过连接点组成一个连通分量；没有重叠；所有基础能力检查通过。
- 一份合法的 Vehicle 应当能按生成的位姿和材料逐个重新放进一个干净的 `FBuildSession`。这条用测试证明，说明它确实符合人工放置的规则。
- `FBuildSession` 不负责供电、拓扑和飞行可行性，所以这些仍要用现有模块检查，不能因为放置测试通过就结束。

### 3. 生成的是能玩的载具

生成器不能只让结构通过检查。最终一份 Vehicle 至少要能：

- 通过 `FShipBody::Build` 和 `FBlockGraph::Build`；
- 有可用的悬浮控制器，并且至少有一套悬浮推进器；
- 至少有一个主要或通用推进器，能够按输入产生平移；
- 满负载请求所有负载时，每个负载都由 `FPowerNetwork` 确认得到 100% 供电；
- 通过 `ABTBVehicle` 的真实初始化，并在真实地图里完成起飞、在空中保持姿态、前进和松开升降后锁定新高度。

最后一条不能用推力相加、质量相减或编辑器的空场景代替。测试参照 [DemoFleetTest.cpp](../../Source/BuiltToBreak/Private/Sim/Tests/DemoFleetTest.cpp)：在 PIE 中创建真实载具，同时请求推进和负载，检查实际推力、实际高度变化和实际供电状态。三档 Vehicle 都应有这样的实机证据。

### 4. 可重复，失败不留下半成品

- 同一请求 + 同一份目录，得到的部件顺序、实例 ID、变换、材料和输出字节应可重复。
- 随机性只来自请求里的 Seed；用局部随机数生成器，不读取系统时间、全局随机状态、指针地址或无序容器遍历顺序。
- 实例 ID 要由种子和序号确定性派生，不能用 `FGuid::NewGuid()` 之类的调用，否则重新生成会改变存档身份。
- 失败时不能返回部分 Design，也不能覆盖上一次成功写出的文件。命令失败应有非零退出码和可定位的错误信息。
- 不要缓存跨请求的“已解析部件表”。第一版直接从传入目录生成；以后若真的需要缓存，要先证明目录变更时缓存会失效。

### 5. 输出只是普通 Design

写出的文件必须能由 `FDesignStore::Load` 读回，部件 ID、类型、位姿和数量保持不变。不要让读取方识别“生成器专用格式”。

生成器的“适配版本”是指：**对当前目录重新生成时，输出仍然正确。** 已保存的旧 Design 由现有读取路径处理，不在这个任务里自动重排或迁移。需要新版本布局时，用参数重新生成。

## 接入 BuildWorkshop（首阶段必须完成）

生成面板是正式工坊的一部分，不是单独的程序、调试命令或另一个窗口。接入要遵守现有的职责划分：

- **`UBTBBuildWidget`** 只负责面板、输入框、标签和 `OnIntent`；不调用生成器，不写文件，不改 `FBuildSession`。
- **`ABTBBuildPlayerController`** 读取面板参数，取 `Workshop->GetCatalog()`，调用生成模块；拿到成功结果后，通过 `FBuildWorkshop` / `FBuildLibrary` 的公共流程创建并打开新目标。参数错误和生成失败走现有错误反馈。
- **`FBuildWorkshop` / `FBuildLibrary`** 继续负责当前目标、名称、保存、加载和切换；不要复制一套目标管理逻辑。
- 命令和工坊生成必须调用同一个模块入口。不要在命令里和工坊里各写一份行为不同的“简化生成”。

首阶段的面板行为：

- 只在 Vehicle 可用的目标页签（**Design**、**Enemy**）出现/可用。Building 和 Base 页签在各自阶段实现前必须明确禁用或不可用，不能生成类型错误的 Design。
- 目标类型跟随当前页签，不再让用户重复选择 Kind。
- 至少提供 `Class`、`Seed`、`TurretCount` 和 Design 名称，再提供一个明确的生成按钮。不能每改一个字段就自动生成或自动写盘。
- 点击生成后，用**工坊当前的 Part Catalog** 生成。所有校验通过后才保存并切换目标。默认总是创建一个新目标；如果同名 Design 已存在，要清楚报错，不能静默覆盖。
- 成功后的 Design 必须立即出现在工坊中并可编辑、保存、关闭重开；后续手工修改产生的撤销/重做按现有工坊规则处理。生成动作本身像“打开/复制一个 Design”，不要求进入撤销历史。
- 失败（参数无效、目录无解、名称冲突、保存失败）时，当前打开的 Design、选择和镜头保持不变，文件库中不能留下半成品。若文件写入后打开失败，要清掉刚创建的文件或把失败与文件位置说清楚。
- 成功反馈要给出目标名和可核对的指标（如部件数、炮塔数、质量、供电），数据来自生成结果，不要在 UI 重新算一套。
- 新增玩家可见文字按项目规则进入 `DT_Localization`，中英文位置参数一致；生成面板的输入框获得焦点时，不能把数字/字母泄漏成工坊的移动或旋转快捷键。
- 面板不能遮住工坊主体或关键操作。要在 1280×720 的真实工坊画面中检查布局、焦点和反馈，不能只看自动化日志。

现有 `GenerateOutpostForEnemy` 是 Building 页签旧流程。Vehicle 阶段不要为了复用而改动它；到 Building 阶段再决定如何把它的真实需求迁移到统一生成能力。

## AI 开发和评测相关

### 首阶段：让 AI/自动化可以稳定调用

- 核心生成器保持无界面、无隐藏全局状态；命令行无需启动 PIE 或打开 Editor 界面。AI 代理应能只依赖仓库、任务说明和命令输出推进，不依赖创建者桌面上的手工状态。
- 生成结果除 Design 外还要有一个结构化的生成报告，至少包含：请求回显、生成器版本、当前目录指纹、成功/失败，以及部件数、质量、炮塔数、供电供需、悬浮/推进能力等已由现有规则算出的指标。报告可以输出为 JSON 或命令的稳定输出；不要改写 Design JSON。
- 生成器版本在生成决策或输出语义变化时递增；目录指纹在目录相关参数变化时必须变化。版本/指纹用于未来场景固定输入，不是新的 Design 字段。
- 报告中的指标必须来自同一份 `FShipBody`、`FPowerNetwork`、拓扑等现有计算结果，不能在报告和 UI 中各算一次。
- AI 辅助写出的实现和人工实现使用相同的源码、测试和证据标准；报告里不把“AI 写的”当作降低要求的理由，也不要求额外的参与度签字。

### 后续：用越来越难的测试场景评级

以下属于未来评测层，不属于本任务的 Generator，也不要求首阶段实现：

- 场景由**固定输入**定义：生成参数、生成器版本、目录指纹或目录快照、场景布置/对手/目标、时间限制、允许的操作和通过标准。同样的场景重复运行必须有可比较的结果。
- Generator 只提供可复现的 Design 夹具和报告。场景搭建、AI 行为、指标采集和等级计算由独立层负责；不要为了让某个场景好评分而修改生成规则或把分数写进 Design。
- 难度要逐级增加，但等级必须由**真实运行结果**决定，不能由“Generate 了更多炮塔”或生成参数推导。建议把“连续完整通过的最高等级”作为默认评级；部分分数可以另记，但不能替代未通过的等级。
- 难度阶梯要有版本：提高难度时新增等级或新版本场景，不静默修改旧场景的门槛。这样旧结果仍可复现，也能看出实现是否真的变强。
- 被测 AI 走和玩家相同的入口：工坊/生成使用公共 API，飞行、战斗和任务输入使用游戏现有的模拟输入路径（例如 `FInputFrame`）；不能直接改状态、绕过供电/碰撞或写存档拿分。
- 生成器未来要根据评测需求扩展受控难度参数，但这必须在评测目标明确后再加；首阶段的 `Seed`、`Class`、`TurretCount` 是基础，不要先写死整套评分假设。

Vehicle 先证明自己是一个可靠的夹具来源；场景评级应作为后续独立任务设计，不与 Vehicle 的完成标准绑在一起。

## 版本适配测试（本任务的重点）

除了用当前目录生成，还必须在内存中构造修改过的目录来验证生成器没有偷用旧快照。测试通过 `ResolvePartCatalog` 构造真实目录，或直接构造合法的 `FDesignCatalog` 快照；不要求改资产。

| 目录变化 | 生成器必须怎样表现 | 最低测试方式 |
|---|---|---|
| 质量、耐久等数值变化 | 不改变代码即可用新数值重新计算；结果中由目录解析出的数值随之变化 | 改动基线中用到的部件数值，同参数重新生成，重新计算质量和耐久并与期望比较 |
| 占格尺寸或连接点变化 | 用新的尺寸和连接点重新布局；不能假定某个部件永远是 1×1×1，也不能沿用旧坐标 | 改一个在用部件的尺寸，重新生成；修改仍然可满足时要求成功并反映新占格 |
| 增加具备所需能力的新部件 | 它能作为候选被发现，不需要按旧 ID 写分支 | 用新 ID 提供原本由旧部件承担的某项能力，移除旧候选，要求生成时使用新部件 |
| 部件 ID 改变、能力保留 | 生成仍然成功 | 同能力换成不同 ID 的合成部件 |
| 所需能力被移除，或目录无解 | 清楚报错，指出缺少的能力；不发布半成品，不回退到写死的 ID | 移除唯一候选，断言失败和原子性 |
| 同一目录重复生成 | 完全一致 | 两次生成比较部件 ID、变换、顺序、保存文本和报告 |
| 不同 Seed / Class / TurretCount | 结果按请求变化，炮塔数量精确等于请求 | 多 Seed 与三档测试，比较结构差异和实际计数 |
| 目录或生成器版本改变 | 报告能区分两次生成，不能拿旧报告冒充新生成 | 比较目录指纹和版本字段；调换一个相关数值时指纹必须变化 |

这些测试必须包含至少一份合成目录，而不只是随包目录上的烟测。否则“新 Part 会自动纳入、旧参数会跟着变”只是口头保证。

## 自动化与本地验证

建议的自动化拆分：

| 测试 | 放在哪里 | 覆盖 |
|---|---|---|
| `BTB.DesignGeneration.Vehicle` | 新模块 | 当前目录、三档、多个 Seed、参数、确定性、连通、供电、质量与推力条件、存读往返、按位姿重放、报告稳定性 |
| `BTB.DesignGeneration.CatalogChanges` | 新模块 | 上表的合成目录变更、无解时的失败和原子性 |
| `BTB.Editor.GeneratedVehicleFlight` | `BuiltToBreak` | PIE 中真实载具初始化、全负载供电、起飞、姿态、升降锁高；三档各至少一份 |
| `BTB.Editor.WorkshopGeneration` | `BuiltToBreak` | 通过正式工坊面板生成 Design；Design/Enemy 页签；目标打开、可编辑、可保存；同名/非法参数失败后原 Design 不变；Building/Base 页签不可误用 |
| 现有本地化与界面检查 | `BuiltToBreak` | 新增文字中英文一致；输入焦点不触发工坊快捷键；真实 1280×720 画面无遮挡 |

本地验证至少记录：

1. 新模块和 Editor 构建成功；新增自动化通过。
2. 用命令生成的文件经 `FDesignStore::Load` 读回，再用真实载具初始化并跑过 PIE 验证。
3. 从真实 BuildWorkshop 面板生成一份 Design，确认它已进入设计库、可在工坊中继续编辑和保存；检查生成失败不会覆盖原 Design。
4. 用独立 `UserDir` 截图检查工坊实际画面，以及新增 UI 在英文和简体中文下的文字和占位符。
5. 项目已有自动化没有回归。合并前按项目标准运行完整验证入口；不要把日志里的通过写成目视或打包通过。
6. 报告里分开写：Editor 构建、自动化、本地命令、工坊 PIE/目视；没跑的范围直接说明。

## 里程碑

### M0：方案评审

先交一页设计说明，不改大段代码：

- 请求参数和 Light / Medium / Heavy 的目标；
- 从目录发现候选部件的方式；
- 布局和装配的步骤，如何避免写死部件尺寸与 ID；
- 工坊面板、控制器、库和生成模块的调用关系；
- 生成报告要带哪些可核对字段，未来场景层如何固定版本；
- 上面几类测试分别怎样证明要求。

确认后再进入实现，避免先搭出一套和现有构建规则平行的系统。

### M1：一条 Vehicle 链路

完成新模块、请求与结果、单档生成、确定性输出、生成报告、本地命令、`FDesignStore` 存读和基础自动化。演示生成一份文件。

### M2：Vehicle 核心完成

三档和指定炮塔数都可用；补齐供电、真实飞行、目录变更测试和文档。此阶段命令行结果应可供人工检查和未来自动化使用。

### M3：接入 BuildWorkshop

完成生成面板、控制器流程、目标创建/保存/打开、错误反馈、本地化和正式工坊测试。**Vehicle 阶段到 M3 才算完成并进入评审**，不是 M2。

### M4：Building

评审通过后，再根据 Building 的真实规则增加独立的请求和生成流程。让它符合禁止驾驶舱/机库/核心部件、地基支撑、连接和结构校验，并通过实际加载与放置验证。需要表示“储物 / 机器人 / 装甲”等语义时，先提出明确的数据字段或标签方案，不要用 `ResourcePath` 或 ID 子串猜。整合现有 `GenerateOutpostForEnemy`，不要保留两套并行的生成逻辑。

### M5：Base

最后加入 Base：调用现有 `ValidateBaseDesign`、机库尺寸和入口规则，正确生成核心引用、地基和机库顺序，并验证真实部署和机库净空。Building / Base 共用的机制只有在第二个真实消费者出现后才从 Vehicle 代码中抽取。

### M6：AI 评测场景与评级（后续）

在生成器稳定、BuildWorkshop 可用之后，单独设计并实现评测层：固定版本的场景定义、递增难度、真实运行的指标采集、评级和复现方式。Generator 负责提供受控参数和固定夹具；场景和评分不能反向污染生成器规则。开始前需要明确被评对象和动作接口，不在本任务首阶段实现。

## 完成清单

- [ ] `Source/BTBDesignGenerator/` 已建立并接入项目，核心逻辑接收调用者传入的目录。
- [ ] 本地命令可生成并保存 Design；失败不覆盖已有文件。
- [ ] 生成器返回结构化报告，带版本、目录指纹、请求和现有规则算出的指标；Design 格式保持不变。
- [ ] Light / Medium / Heavy 和 `Seed` / `TurretCount` 生效，三档结果有实际差异。
- [ ] Vehicle 通过人工放置重放、连接、供电和飞行要求。
- [ ] 目录数值、尺寸、能力新增/移除的测试通过，且没有硬编码的 Part 参数副本。
- [ ] 真实 PIE 记录了三档载具的初始化、供电和飞行结果。
- [ ] 正式 BuildWorkshop 面板已接入：生成后自动保存并打开为可编辑 Design；失败不破坏当前 Design；不能静默覆盖同名 Design。
- [ ] Design/Enemy 页签的 Vehicle 生成可用；Building/Base 在对应阶段前不会误生成。
- [ ] 新增工坊文字已本地化，输入焦点、1280×720 实际布局和反馈已检查。
- [ ] AI/自动化需要的无界面入口和报告已就绪；没有把场景评级或 AI 行为混进生成器。
- [ ] 没有改动随包示例内容、玩家存档、Design JSON 兼容性或无关模块。
- [ ] 更新开发说明，写清模块、两个入口、测试和仍有限制。

## 评审时重点看

1. 目录从哪里进入，目录变化后哪一行会重新读取它？
2. 如果明天新增一个发电机或推进器，生成器凭什么发现它？
3. 如果某个部件从 1×1×1 变成 2×2×2，布局在哪一步跟着变？
4. 工坊生成和命令生成是否调用同一个入口？工坊失败时当前 Design 是否保持不变？
5. 哪些结论来自公式，哪些来自真实 PIE 日志？工坊画面是否真的检查过？
6. 生成报告是否足以让未来的评测层固定生成器版本、目录版本和指标？
7. 有没有把某份示例或现有测试里的门槛当成通用生成规则？
