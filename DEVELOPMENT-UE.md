
# BuiltToBreak UE 开发日志

2026-12-03 开始 P0 移植。在空白 UE 场景使用 Finch 构型驱动原生实例化、确定性查询和 Chaos 刚体探针。用 UE 内置立方体代表部件，正式资源、连接图和供电随玩法迁移进入。入口、参数、结果与未验收项见 [P0 运行说明](Docs/Migration/P0-Runbook.md)。

```text
Source/BuiltToBreak/
├── Public/Migration/
│   └── BTBBenchGameMode.h
└── Private/Migration/
    ├── BTBBenchGameMode.cpp
    ├── BenchDesign.{h,cpp}
    ├── BenchFleet.{h,cpp}
    ├── BenchGpu.{h,cpp}
    ├── BenchQuery.{h,cpp}
    ├── BenchChaos.{h,cpp}
    └── BenchCompoundBody.h
```

```mermaid
flowchart TD
    A["ABTBBenchGameMode::StartPlay"] -->|query| Q["RunQueryProbe"]
    A --> D["LoadBenchDesign"]
    D -->|40 艘查询| Q40["RunFleetQueryProbe → TestPair"]
    D -->|assembly| G["AssembleBenchRecords"]
    D -->|fleet| F["FBenchFleet::Create"]
    D -->|physics| C["FBenchChaos::Create"]
    F --> U["Tick → FBenchFleet::Update"]
    U --> GPU["FBenchGpu::Sample → WriteReport"]
    C --> X["Tick (PostPhysics) → FBenchChaos::Finish"]
    X --> S["SplitProbeHull → 登记子体与验证"]
    S -->|通过| P["销毁父 Actor"]
    S -->|失败| R["销毁当前舰已生成的子 Actor"]
    Q --> J["ABTBBenchGameMode::Finish → JSON"]
    Q40 --> J
    G --> J
    GPU --> J
    P --> J
    R --> J
```

[运行入口](Source/BuiltToBreak/Private/Migration/BTBBenchGameMode.cpp) ·
[构型读取](Source/BuiltToBreak/Private/Migration/BenchDesign.cpp) ·
[实例化](Source/BuiltToBreak/Private/Migration/BenchFleet.cpp) ·
[RHI 采样](Source/BuiltToBreak/Private/Migration/BenchGpu.cpp) ·
[查询](Source/BuiltToBreak/Private/Migration/BenchQuery.cpp) ·
[接触和切分](Source/BuiltToBreak/Private/Migration/BenchChaos.cpp)

P1 的 B02 构型数据层由 `BTBRuntime` 提供，默认目录位于 [Config/DesignParts.json](Config/DesignParts.json)。编辑器命令行和 P0 探针共用交换格式的结构校验与坐标转换。用法和验证见 [构型格式](Docs/Migration/DesignFormat.md#ue-使用与验收)。

```text
Source/
├── BTBRuntime/
│   ├── BTBRuntime.Build.cs
│   ├── Public/Design/DesignStore.h
│   └── Private/
│       ├── BTBRuntime.cpp
│       └── Design/
│           ├── DesignStore.cpp
│           └── Tests/DesignStoreTest.cpp
└── BuiltToBreak/
    ├── Public/Design/BTBDesignPreview.h
    └── Private/Design/
        ├── BTBDesignPreview.cpp
        ├── BTBMigrateDesignCommandlet.{h,cpp}
        └── Tests/DesignPreviewTest.cpp
```

```mermaid
flowchart TD
    A["UBTBMigrateDesignCommandlet::Main"] --> B["FDesignStore::LoadCatalog"]
    B -->|成功| C["FDesignStore::Load"]
    C --> D["Decode → ReadTransform / ResolvePart"]
    D -->|全部通过| E["发布构型快照"]
    B -->|失败| F["输出错误并退出"]
    D -->|失败| F
    E -->|指定输出| G["FDesignStore::Save → Encode → Decode"]
    G -->|验证通过| H["PublishFile → 临时文件 → 替换"]
    G -->|验证失败| F
    H -->|写入或替换失败| F
    I["LoadBenchDesign → FDesignStore::DecodeFixture"] --> D
    E -->|指定 Topology| J["FBlockGraph::Build"]
    J --> K["PlaceConnections → FindMatch → 双向 CSR"]
    K --> L["FBlockGraph::FindComponents → 输出连通分量"]
    J -->|连接数据缺失| F
```

[命令行入口](Source/BuiltToBreak/Private/Design/BTBMigrateDesignCommandlet.cpp) ·
[构型读写](Source/BTBRuntime/Private/Design/DesignStore.cpp) ·
[自动化案例](Source/BTBRuntime/Private/Design/Tests/DesignStoreTest.cpp)

静态构型拓扑先落在现有 `BTBRuntime` 模块。图索引遵循构型部件顺序，跨快照比较应使用部件 ID。Unity 物理场景的运行时边集、删除后局部重探及 Chaos 断开交由后续阶段验收。[拓扑源码](Source/BTBRuntime/Private/Design/DesignTopology.cpp) · [Finch 拓扑测试](Source/BTBRuntime/Private/Design/Tests/DesignTopologyTest.cpp)

灰盒场景的编辑入口是 [BTBDesignPreview](Source/BuiltToBreak/Public/Design/BTBDesignPreview.h)，由 Editor 按钮或命令行触发。命令行另用 UE 保存 API 写入新关卡。

```mermaid
flowchart TD
    A["RebuildPreview 或 SavePreviewMap"] --> B["ABTBDesignPreview::TryRebuildPreview"]
    B --> C["FDesignStore::LoadCatalog → Load"]
    C -->|校验通过| D["注册隐藏的候选部件"]
    C -->|失败| E["保留原部件并返回错误"]
    D -->|注册失败| X["销毁候选部件"] --> E
    D -->|全部注册| F["替换原部件并显示"]
    F -->|命令行| G["UPackage::SavePackage"]
    F -->|编辑器| H["标记关卡待保存"]
```
