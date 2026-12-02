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
- UE 的 `BTBMigrateDesign` 计划接入同一输入，先完成校验，再解析稳定 ID 和变换，最后输出可编辑数据资产。在每端用 95 部件、15 部件类型、4 炮塔及每实例的 ID/姿态作为第一道门槛。连接数、供电覆盖和世界包围盒须等真实装配后测量。
- 当前可运行的 [参考校验器](../../Tools/Migration/verify-finch.mjs) 校验 Finch 数据、部件映射、数量、轴序，并可与 Unity 固定 Git 提交逐实例比对。Unity 6000.6.8f1 的批处理资产审计将源 Finch 判为 valid（95 部件）。Unity 运行时载入 v1、UE 转换器与装配属于 P1 的实际验收。
