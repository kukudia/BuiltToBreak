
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
    ├── BenchQuery.{h,cpp}
    ├── BenchChaos.{h,cpp}
    └── BenchCompoundBody.h
```

```mermaid
flowchart TD
    A["ABTBBenchGameMode::StartPlay"] -->|query| Q["RunQueryProbe"]
    A --> D["LoadBenchDesign"]
    D -->|assembly| G["AssembleBenchRecords"]
    D -->|fleet| F["FBenchFleet::Create"]
    D -->|physics| C["FBenchChaos::Create"]
    F --> U["Tick → FBenchFleet::Update"]
    C --> X["Tick (PostPhysics) → FBenchChaos::Finish"]
    X --> S["SplitProbeHull → 登记子体与验证"]
    S -->|通过| P["销毁父 Actor"]
    S -->|失败| R["销毁当前舰已生成的子 Actor"]
    Q --> J["ABTBBenchGameMode::Finish → JSON"]
    G --> J
    U --> J
    P --> J
    R --> J
```

[运行入口](Source/BuiltToBreak/Private/Migration/BTBBenchGameMode.cpp) ·
[构型读取](Source/BuiltToBreak/Private/Migration/BenchDesign.cpp) ·
[实例化](Source/BuiltToBreak/Private/Migration/BenchFleet.cpp) ·
[查询](Source/BuiltToBreak/Private/Migration/BenchQuery.cpp) ·
[接触和切分](Source/BuiltToBreak/Private/Migration/BenchChaos.cpp)
