# 部件表制作

Unity `25b5ce24` 为固定基线的部件 Prefab 提供了批量编辑入口。UE 工坊和构型读档共用 `Config/DesignParts.json`。下列命令可把这一目录导出成 UTF-8 CSV，编辑后先检查再应用。

```powershell
node Tools/Migration/author-design-parts.mjs export Saved/DesignParts.csv
# 用表格软件编辑并保存为 CSV UTF-8
node Tools/Migration/author-design-parts.mjs check Saved/DesignParts.csv
node Tools/Migration/author-design-parts.mjs apply Saved/DesignParts.csv
git diff -- Config/DesignParts.json
```

导出要求目标 CSV 尚不存在。行列可以重排，表头和每个部件的 ID、路径、角色、尺寸需保持原值。清空参数单元格会沿用目录中的当前值。可编辑质量、耐久、爆炸、推力和供电字段。单位以列名为准，数字使用英文小数点。每次修改前从当前目录导出，避免旧表的非空值覆盖其他修改。应用到副本时在命令末尾添加 `--catalog <path>`。

修改会成批校验。缺行、重复部件、身份变化、无对应组件的参数、非法值和最低功率超过额定功率均会报告失败。通过后一次替换目录。重新进入工坊或重新加载构型时读到新值。尺寸、碰撞和连接点一起影响拓扑与实例，尺寸列只读。建造成本、武器、货舱和无人机参数各由现有运行模块维护，仍待统一为可编辑目录字段。固定 Unity Prefab 的[导出工具](../../Tools/Migration/export-design-parts.mjs)用于迁移基线，直接执行写入模式会以基线参数刷新目录。

源码推导的数据流如下。

```mermaid
flowchart LR
    CSV["CSV"] --> Apply["applyTable"]
    Apply -->|校验失败| Error["显示行或字段错误"]
    Apply -->|通过| Catalog["Config/DesignParts.json"]
    Catalog --> Store["FDesignStore::LoadCatalog"]
    Store --> Workshop["FBuildWorkshop::Initialize"]
    Workshop --> Palette["UBTBBuildWidget::RebuildPartPalette"]
    Workshop --> StoreLoad["FDesignStore::Load → ResolvePart"]
```

[CSV 工具](../../Tools/Migration/author-design-parts.mjs) · [目录读取](../../Source/BTBRuntime/Private/Design/DesignStore.cpp) · [工坊会话](../../Source/BTBRuntime/Private/Build/BuildWorkshop.cpp) · [部件栏](../../Source/BuiltToBreak/Private/UI/BTBBuildWidget.cpp)

在目录副本验证了 26 项无修改回写、清空质量保持 2 kg、耐久由 150 改为 175.5、预检不落盘、拒绝末行路径修改和不适用的发电字段。无修改和被拒绝的导入前后 SHA-256 一致。UE 5.9 Editor 的 `BTBMigrateDesign -Catalog=<edited.json> -Input=Docs/Migration/Fixtures/Finch.design.json -Output=<copy> -Topology` 读取修改后的目录并写出 Finch 副本，识别 95 部件、15 类型、4 炮塔和 125 边组成的单一连通组。工坊与部件栏沿[正式入口源码](../../Source/BuiltToBreak/Private/Build/BTBBuildGameMode.cpp)核对目录来源。按照本轮范围，已有工坊行为沿用既有验收。
