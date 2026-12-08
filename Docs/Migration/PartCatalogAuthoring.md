# UE 部件目录制作

运行时部件配置来自 `/Game/BTB/Parts/DT_PartStats` 和表内引用的 `DA_Part_*`。在 Content Browser 打开 **Content/BTB/Parts**：

| 要改什么 | 打开哪里 |
| --- | --- |
| 批量比较质量、耐久、占用格尺寸、碰撞盒尺寸和碰撞伤害 | 打开 **DT_PartStats**，在表格比较各行，在 Row Editor 修改并保存。 |
| 更换模型、炮塔/通用推进器骨骼网格、图标、连接点 | 在对应表行双击 **Part**，修改 Data Asset 的 Presentation 或 Connections。 |
| 调发电、输电、用电、推力、悬浮控制或爆炸 | 在部件 Data Asset 展开对应分组。启用部件所需的可选配置，Power Role 会显示该角色使用的参数。 |

每种部件占一行。行名供编辑查找，Sort Order 控制目录顺序；构型通过 Data Asset 的 **Part ID** 查找，不依赖行名或资产名。已有 ID 与 Legacy Prefab Path 不应改动。新增部件时，创建 **BTB Part Asset**，填写唯一且稳定的 ID（建议 32 位 GUID），再给表添加一行并指定 Part。全新 UE 部件可将 Legacy Prefab Path 留空。改变尺寸时一起核对模型适配、碰撞与连接点。连接点用部件局部厘米坐标；Normal 是指向外侧的单位向量。

保存后重新进入工坊或重新装载关卡/载具；已创建的会话和实例继续使用其装配时取得的快照。缺少模型或图标时保留简模或文字。独立的建筑简模和关卡手工布景保持原样。构型存档继续使用原有 JSON 交换格式。建造成本、武器射击、货舱与无人机逻辑中原来由各模块管理的参数未并入本次目录迁移。

```mermaid
flowchart LR
    Table["DT_PartStats"] --> Resolve["LoadPartCatalog → ResolvePartCatalog"]
    Parts["各 DA_Part"] --> Resolve
    Resolve -->|完整校验通过| Workshop["FBuildWorkshop::Initialize"]
    Resolve -->|完整校验通过| Design["FDesignStore::Load → ResolvePart"]
    Workshop --> Palette["UBTBBuildWidget：图标／BTBBuildStage：网格"]
    Design --> Vehicle["ABTBVehicle::InitializeResolvedDesign"]
    Resolve -->|失败| Error["指出行与字段组，保留调用者原快照"]
```

[目录校验](../../Source/BTBRuntime/Private/Design/Parts/PartCatalog.cpp) · [可编辑字段](../../Source/BTBRuntime/Public/Design/Parts/PartCatalogAsset.h) · [构型读写](../../Source/BTBRuntime/Private/Design/DesignStore.cpp) · [工坊会话](../../Source/BTBRuntime/Private/Build/BuildWorkshop.cpp) · [载具装配](../../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)

旧表已归档为 [LegacyPartCatalog.json](Fixtures/LegacyPartCatalog.json)，只用于历史对照和显式编辑器迁移。项目正常使用时无需导入，也不会从 JSON 回退。需要在空目录复现迁移时，命令拒绝覆盖已有资产；先备份，使用空的隔离 checkout 操作。

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$project = (Resolve-Path BuiltToBreak.uproject).Path
$legacy = (Resolve-Path Docs/Migration/Fixtures/LegacyPartCatalog.json).Path
& $editor $project -run=BTBImportPartCatalog "-Input=$legacy" -unattended -nullrhi
& $editor $project -run=BTBImportPartCatalog -VerifyOnly "-Input=$legacy" -unattended -nullrhi
# 日常校验不带旧输入，允许合法的有意调参。
& $editor $project -run=BTBImportPartCatalog -VerifyOnly -unattended -nullrhi
```
