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
| `cargo` | Finch 夹具中为空，源字段保留。完整货舱、机库和建筑数据在对应迁移阶段扩展契约，并另增样本。 |

轴变换统一为 `C(x,y,z) = (z,x,y)`。Unity 写入的位移量 `p` 映射为 UE `100*C(p)`（cm），格数只重排，旋转用 `C*R*C⁻¹`。这次循环置换的行列式为 +1，四元数可直接重排为 `(z,x,y,w)`。用非对称尺寸和 90° 旋转做回归，避免正方体或单位旋转掩盖轴序错误。

v0 读取依赖版本化路径映射，缺失或路径/ID 冲突时在实例化前报错，并列出部件及实例 ID。导入失败应保持原场景及已导入构型，禁止静默跳过失败部件。完整世界或进度存档仍按 Q7 从新档开始。建筑的基础、机库和货舱完整交换规则跟随各自的 ParityMatrix 行推进。

## 两端验收

- Unity 的 `BlueprintLoader.TryRead → JsonUtility.FromJson<BlockDataList>` 读取现有格式字段。v1 样本保留其原有形状。实际改用共享数据时，通过构型加载入口确认原位姿、部件引用、数量和装配结果。
- UE 通过 `BTBMigrateDesign` 验证或导出构型 JSON。`-Topology` 输出静态图的边数和连通分量。实际装配连接、供电覆盖和世界包围盒在玩法验证中测量。
- 当前可运行的 [参考校验器](../../Tools/Migration/verify-finch.mjs) 校验 Finch 数据、部件映射、数量、轴序，并可与 Unity 固定 Git 提交逐实例比对。Unity 6000.6.8f1 的批处理资产审计将源 Finch 判为 valid（95 部件）。Unity 运行时载入 v1 与实际装配属于 P1 的后续验收。

## UE 使用与验收

`BTBRuntime` 的 [FDesignStore](../../Source/BTBRuntime/Public/Design/DesignStore.h) 负责构型读写。当前 [部件目录](../../Config/DesignParts.json) 来自 Finch 的 15 个部件定义，含连接与供电参数，供 B02 和 P01 验证用。v0 从文件名取得构型 ID，移除可选的 `.design` 后缀，再按路径查表。v1 按 ID 查表，有路径时同时核对。导入按文件顺序保留实例，验证全部通过后才替换当前构型。

保存从 UE 局部位姿反向换算到交换坐标，并将 v0 升级为 v1。货舱等尚未接入玩法的字段按原 JSON 值保留。Windows 上先保存同目录临时文件，再替换目标。构型数据仍可直接编辑 JSON。正式 UE 部件资源、DataAsset 和运行时物理装配待后续接入。

部件目录可附带 `connection`，保存部件原点下的探测盒中心和按 Prefab 顺序排列的可用连接点。位置按 UE 轴序用厘米表示，法线是单位向量。探测盒宽度按 Unity 的恢复规则取格数乘 100 cm 减 10 cm。连接点的位置只应用部件位姿的旋转与平移。执行以下命令可从固定的 Unity Git 提交核对目录中的数据，省略 `--check` 可重新生成。

```powershell
node Tools/Migration/export-design-parts.mjs D:/git_projects/Unity/HY-Sandbox --check
```

在下方的导入命令加入 `-Topology` 即可检查静态图。图从每个连接点沿法线外移 5 cm，以半径 8 cm 球探测目标部件编辑盒，再匹配 25 cm 内的反向连接点。单向命中即可在构型图中生成一条双向边。当前只使用 Finch 的编辑盒和可用连接点。Unity 运行时的其他 Collider、层过滤、互占连接点和动态拆装仍需独立逐边对照。

部件目录还可附带 `power`，描述 Prefab 上的无线供电组件。`generator` 用 `outputPower`，`relay` 用 `powerRangeCm` 与 `connectionRangeCm`，`load` 用 `minWorkingPower` 与 `standardWorkingPower`，三者都带 `offsetCm`（组件相对部件原点的位置，按 UE 轴序用厘米表示）。Unity 的供电范围以米保存，导出时乘 100。上面的 `--check` 命令同时核对连接点与供电数据。

`BTBRuntime` 的 [FPowerNetwork](../../Source/BTBRuntime/Public/Power/PowerNetwork.h) 按单位局部坐标的轴对齐盒把中继与发电机连成电网，再按已启动负载的剩余需求比例分配；覆盖固定在船体坐标系，转向与移动不改变电网成员。同一负载可被多个独立电网叠加补足，空闲负载不占功率。`BTB.Power.Network` 验证阈值、边界、叠加、禁用与对角覆盖，`BTB.Power.Catalog` 验证导出字段和失败隔离，`BTB.Power.Finch` 用样本验证 2 发电机、8 中继、28 负载的分配，以及移开唯一覆盖中继后的失电和重连恢复。真实工作请求由后续飞行与武器控制设置，尚无玩法入口。

UE 5.9 Editor 命令行实测 Finch 共 125 条静态边，95 个部件属于同一个连通分量。`BTB.Design.Topology` 验证了双向邻接、连接方向及桥接部件移除后的分组。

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
