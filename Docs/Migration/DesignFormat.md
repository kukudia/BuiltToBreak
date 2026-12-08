# 构型数据格式

**构型（Design）**是可命名、保存和重建的部件组合。界面使用「构型库」「保存构型」「载入构型」，英文用 Designs / Save Design / Load Design。新代码使用 `Design`，共享仓库使用 `designs/*.design.json`。Unreal Engine 的 Blueprint 资产沿用 Blueprint、UE 蓝图和 `BP_`。Unity 的 `BlueprintLoader`、`WorldBlueprints`、旧文件路径等保留为源接口。

## Finch 交换样本 v1

[Finch.design.json](Fixtures/Finch.design.json) 由已固定的 Unity 提交中的 `Assets/Resources/WorldBlueprints/Enemies/CODEX_E01_Finch.json` 派生。样本保留 `blocks` 原顺序与 Unity 各字段，并增加根级 `schemaVersion: 1` / `designId: "finch"` 和部件级 `partId`。导入比较使用的部件 ID 与实例顺序来自源构型。共享仓库建立后，生产数据放在共享仓库，本目录保存固定版本的验收样本。

| 字段 | v1 约定 |
|---|---|
| `schemaVersion` | 整数 1。缺省的旧构型按 v0 读取，无法识别的版本报错。 |
| `designId` | 稳定的构型标识，当前样本为 `finch`，显示名可独立修改。 |
| `blocks[].id` | 单个构型内的实例 ID，非空且唯一，字符串精确保留。 |
| `blocks[].partId` | 稳定部件类型 ID。预置样本沿用 Unity Prefab GUID 作为固定字符串标识。UE 通过部件目录映射到资源。 |
| `blocks[].resourcePath` | Unity 兼容别名。v1 若同时携带此值，须与部件定表一致。v0 使用路径精确查表获得 ID。 |
| `x/y/z` | 构型坐标系中的正整数格数。Finch 每格 1 m。 |
| `posX/Y/Z` | 序列化位置，单位 m，轴序取 Unity 的右、上、前。Finch 的样本坐标直接沿用原值。带放置锚点的生产导入须先还原并保留显式放置偏移。 |
| `rotX/Y/Z/W` | 有限值、近似单位长度的四元数，允许 `q` 与 `-q` 等价。 |
| `cargo` | 每块的货舱内容数组。UE 与 Unity 兼容读取数字 `kind`（0 特殊部件、1 金币、2 科技）和名称；`SpecialPart` 必须带 `resourcePath`，`amount` 为正整数。无法识别的旧数组按不透明字段原样保留，空数组表示显式清空。 |
| `siegeCoreId` | 指定基地核心的部件实例 ID，精确匹配 `blocks[].id`。工坊草稿可留空。 |
| `foundation` | 基地地基的 `width`、`length`、`offsetX`、`offsetZ`，单位 m，按 Unity 的 X/Z 坐标保存。 |
| `blocks[].hangarEntrance` | 机库入口，0 为前门，1 为顶门。机库身份由目录角色决定，尺寸沿用 `x/y/z`。 |

轴变换统一为 `C(x,y,z) = (z,x,y)`。Unity 写入的位移量 `p` 映射为 UE `100*C(p)`（cm），格数只重排，旋转用 `C*R*C⁻¹`。这次循环置换的行列式为 +1，四元数可直接重排为 `(z,x,y,w)`。用非对称尺寸和 90° 旋转做回归，避免正方体或单位旋转掩盖轴序错误。

v0 读取依赖版本化路径映射，缺失或路径/ID 冲突时在实例化前报错，并列出部件及实例 ID。导入失败应保持原场景及已导入构型，禁止静默跳过失败部件。完整世界或进度存档仍按 Q7 从新档开始。建筑的基础、机库和货舱完整交换规则跟随各自的 ParityMatrix 行推进。

返航写入使用同一 v1 编码：按部件 `id` 覆盖 `cargo`，不追加；写入前校验 JSON，成功后先生成 `.cargo.bak` 再原子替换。因此“重读构型 → 再次返航”不会把同一批货物计两次。[SalvageFinch.design.json](Fixtures/SalvageFinch.design.json) 是回收冒烟样本：95 部件，含 2 个特殊货仓、1 个金币仓、1 个采集机容器和 2 个科技仓，部件数与质量/耐久/碰撞和 Finch 一致。

## 两端验收

- Unity 的 `BlueprintLoader.TryRead → JsonUtility.FromJson<BlockDataList>` 读取现有格式字段。v1 样本保留其原有形状。实际改用共享数据时，通过构型加载入口确认原位姿、部件引用、数量和装配结果。
- UE 通过 `BTBMigrateDesign` 验证或导出构型 JSON。`-Topology` 输出静态图的边数和连通分量。实际装配连接、供电覆盖和世界包围盒在玩法验证中测量。
- 当前可运行的 [参考校验器](../../Tools/Migration/verify-finch.mjs) 校验 Finch 数据、部件映射、数量、轴序，并可与 Unity 固定 Git 提交逐实例比对。Unity 6000.6.8f1 的批处理资产审计将源 Finch 判为 valid（95 部件）。Unity 运行时载入 v1 与实际装配属于 P1 的后续验收。

## UE 使用与验收

`BTBRuntime` 的 [FDesignStore](../../Source/BTBRuntime/Public/Design/DesignStore.h) 负责构型读写。当前 [UE 部件目录](PartCatalogAuthoring.md) 来自 DataTable 和逐部件 Data Asset，含连接与供电参数，供 B02 和 P01 验证用。v0 从文件名取得构型 ID，移除可选的 `.design` 后缀，再按路径查表。v1 按 ID 查表，有路径时同时核对。导入按文件顺序保留实例，验证全部通过后才替换当前构型。

保存从 UE 局部位姿反向换算到交换坐标，并将 v0 升级为 v1。货舱等尚未接入玩法的字段按原 JSON 值保留。Windows 上先保存同目录临时文件，再替换目标。构型数据仍可直接编辑 JSON。正式 UE 部件资源、DataAsset 和运行时物理装配待后续接入。

部件目录可附带 `connection`，保存部件原点下的探测盒中心和按 Prefab 顺序排列的可用连接点。位置按 UE 轴序用厘米表示，法线是单位向量。探测盒宽度按 Unity 的恢复规则取格数乘 100 cm 减 10 cm。连接点的位置只应用部件位姿的旋转与平移。执行以下命令可从固定的 Unity Git 提交核对目录中的数据，省略 `--check` 可重新生成。

```powershell
node Tools/Migration/export-design-parts.mjs D:/git_projects/Unity/HY-Sandbox --check
```

在下方的导入命令加入 `-Topology` 即可检查静态图。图从每个连接点沿法线外移 5 cm，以半径 8 cm 球探测目标部件编辑盒，再匹配 25 cm 内的反向连接点。单向命中即可在构型图中生成一条双向边。当前只使用 Finch 的编辑盒和可用连接点。Unity 运行时的其他 Collider、层过滤、互占连接点和动态拆装仍需独立逐边对照。

部件目录还可附带 `power`，描述 Prefab 上的无线供电组件。`generator` 用 `outputPower`，`relay` 用 `powerRangeCm` 与 `connectionRangeCm`，`load` 用 `minWorkingPower` 与 `standardWorkingPower`，三者都带 `offsetCm`（组件相对部件原点的位置，按 UE 轴序用厘米表示）。Unity 的供电范围以米保存，导出时乘 100。上面的 `--check` 命令同时核对连接点与供电数据。

`BTBRuntime` 的 [FPowerNetwork](../../Source/BTBRuntime/Public/Power/PowerNetwork.h) 按单位局部坐标的轴对齐盒把中继与发电机连成电网，再按已启动负载的剩余需求比例分配；覆盖固定在船体坐标系，转向与移动不改变电网成员。同一负载可被多个独立电网叠加补足，空闲负载不占功率。`BTB.Power.Network` 验证阈值、边界、叠加、禁用与对角覆盖，`BTB.Power.Catalog` 验证导出字段和失败隔离，`BTB.Power.Finch` 用样本验证 2 发电机、8 中继、28 负载的分配，以及移开唯一覆盖中继后的失电和重连恢复。真实工作请求由后续飞行与武器控制设置，尚无玩法入口。

UE 5.9 Editor 命令行实测 Finch 共 125 条静态边，95 个部件属于同一个连通分量。`BTB.Design.Topology` 验证了双向邻接、连接方向及桥接部件移除后的分组。

## 生产部件属性

部件目录同时保存装配、伤害和飞行所需的 Prefab 数值。初始迁移输入由 `export-design-parts.mjs` 从固定提交导出，`--check` 核对归档；实际配置以 UE 资产为准：

| 字段 | 含义 |
|---|---|
| `role` | `block`、`turret` 或 `cockpit`。驾驶舱决定断裂时保留的分组，同一单位只允许一个。 |
| `gridSizeCells` | 部件格数，按 UE 轴序。建造吸附与占用使用该值。 |
| `massKg` | `Block.RefreshMass`：自定义质量或格体积。 |
| `durability` | `Durability.maxDurability`。 |
| `collision.sizeCm` | BoxCollider 的完整尺寸；连接探测盒与装配碰撞盒共用。 |
| `collision.speedThresholdCmPerSec` | 碰撞伤害速度阈值，Unity 的米乘 100。 |
| `collision.damagePerJoule` | 每焦耳伤害。 |
| `thrust` | `hover` / `main` / `universal` 推进器及其牛顿推力与变化率。 |
| `hover` | 悬浮控制器的目标高度、容差、PID 与姿态参数。 |

`HeightP` 是 Unity 中未序列化的私有常数 0.5，按质量缩放，因此不写入目录；载具绑定按同一规则计算。目录里缺任一必填字段都会拒绝整份目录，与现有 v1 校验一致。

## 装配、伤害与建造

| 模块 | 内容 | 验证 |
|---|---|---|
| [FShipBody](../../Source/BTBRuntime/Public/Assembly/ShipAssembly.h) | 逐部件解析碰撞盒、质量、耐久、质心、解析转动惯量与局部包围盒，记录驾驶舱与悬浮控制器 | `BTB.Assembly.Ship`：手工可算的双盒质量/质心/惯量、90° 旋转互换惯量轴、Finch 592 kg 与质心 (1.858, 0, −141.064) cm |
| 断裂计划 | 移除受损部件后按连通分量分组；驾驶舱组保留单位位姿，其余成为碎片并携带质量与质心；无驾驶舱时保留最大组 | `BTB.Assembly.Ship`：桥接部件移出后保留 1 个部件、碎片 2 个部件；驾驶舱被毁时改保留最大组；全毁无输出；图与刚体部件数不一致被拒绝 |
| [FDamageModel](../../Source/BTBRuntime/Public/Combat/DamageModel.h) | 碰撞能量、按接触分摊、每部件冷却与爆炸保护、玩家冲击遥测 | `BTB.Combat.Damage`：阈值、能量换算（2 kg、5 m/s、阈值 2 m/s → 21 J）、分摊、上限、冷却边界、保护期、禁用与直接伤害 |
| [FBuildSession](../../Source/BTBRuntime/Public/Build/BuildGrid.h) | 半格奇偶锚点、90° 旋转、占用、单驾驶舱、创建/删除/旋转/移动的撤销与重做、构型导出 | `BTB.Build.Grid`：1×1×1 与 2×2×2 的吸附、非对称尺寸旋转重新锚定、重叠拒绝、撤销还原格位与部件数、存读往返 |

图与装配共用 `collision.sizeCm`，避免连接探测与刚体形状出现两套尺寸。断裂计划只描述部件集合与质心；世界侧的新建刚体、速度继承（`v + ω×r`）与碎片生命周期按 C01 在 P2 接入。

## 载具集成

[ABTBVehicle](../../Source/BuiltToBreak/Public/Sim/BTBVehicle.h) 从构型与目录装配 [UBTBHullBody](../../Source/BuiltToBreak/Public/Sim/BTBHullBody.h)（单一 Chaos 复合刚体，95 个盒形状，质量 592 kg），把 38 个供电节点、悬浮控制器与 13 个悬浮推进器注册到世界仿真子系统。

- 悬浮力由固定步内的 `IUnitBody` 直接写入刚体，避免依赖 Actor Tick 顺序；失电时只停止输出，刚体继续受重力。
- 升降目标从出生高度开始；`SetLiftHeld` 复现 Q/E：按住每固定步 ±20 cm，松开把目标吸附到当前高度（源实现的 `wasReleasedThisFrame` 行为）。
- 通用推进器按六向预算与 `FPropulsionControl` 的油门/制动迟滞施力，每个固定步评估一次。
- 刚体阻尼取 `PlayManager` 的分组设置（线性 1.5、角 2.0），源实现对所有装配体使用同一组值。
- `BTB.Sim.Vehicle` 用真实世界 Tick 验证初始化、悬浮施力、目标变化、失电停推与恢复；玩家按键映射与 Unity 运行时数值对照仍未做。


从工程根目录验证并导出 Finch。省略 `-Output` 时只验证。

```powershell
$engine = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$project = (Resolve-Path BuiltToBreak.uproject).Path
$inputPath = (Resolve-Path Docs/Migration/Fixtures/Finch.design.json).Path
$outputPath = Join-Path $PWD 'Saved/DesignChecks/Finch.design.json'
Start-Process -FilePath $engine -ArgumentList @(
    ('"{0}"' -f $project), '-run=BTBMigrateDesign', '-unattended', '-nullrhi',
    ('-Input="{0}"' -f $inputPath), ('-Output="{0}"' -f $outputPath)
) -PassThru -Wait -WindowStyle Hidden
```

UE 5.9.0 CL 60738873 Development Editor 构建和 `BTB.Design.Store` Editor 自动化通过。命令行导出 Finch 得到 95 个部件、15 种类型、4 座炮塔。自动化验证逐部件往返位姿、v0 非对称尺寸与 90° 旋转、兼容字段保留、未知部件失败后保留当前构型，以及保存失败时的文件保护。P0 的 Catamaran 装配和 Finch Chaos 探针继续通过。Unity 运行时重新载入导出的 v1 待验收。

## Finch 灰盒关卡

在 UE 内容浏览器打开 `/Game/BTB/Maps/L_FinchPreview`。选中 Outliner 中的 **Design Preview**，按 F 聚焦。Actor 下的部件是关卡里的可编辑 Static Mesh Component。示例使用引擎内置立方体。炮塔部件带 `DesignTurret` 标签。

在 Details 调整 `Design File`、`Part Catalog File` 或 `Graybox Mesh` 后，点击 **Rebuild Preview**。成功重建将用文件里的值替换此前生成的部件和手动调整，编辑器可撤销。导入出错会保留当前部件。保存关卡会保存部件和场景调整，构型 JSON 仍由存读工具维护。

也可在前面的命令中加入 `-PreviewMap=/Game/BTB/Maps/L_MyDesign` 创建新关卡。该选项只接受新包名，以免覆盖已经编辑的关卡。

UE 5.9 Development Editor、Game 构建及 `BTB.Design.Preview` 和 `BTB.Design.Store` 自动化通过。NullRHI 测试从磁盘重开关卡，检查 95 个部件的组件引用、顺序、位姿、15 种类型、4 个炮塔标记，以及导入失败后原有部件仍然注册并可见。
