# P2 当前状态（2026-12-03）

P2 已建立可从默认地图启动的单舰战斗循环，接入了 P1 的构型、飞行和耐久系统。完整阶段门槛见下表。

## 已建立的闭环

- 默认地图 `L_FinchPreview` 启动 `ABTBPlayableGameMode`；C++ 生成真实 Finch 玩家舰、目标舰、地面和实例化灰盒。
- 键鼠可控制平移、升降、悬浮、制动、观察转向与攻击；玩家输入复用 `ABTBVehicle` 的现有巡航/悬浮命令。
- 目标有驾驶舱弱点和射程/遮挡判断。摧毁 3 个目标获胜；被定时回击摧毁驾驶舱则失败；两种结果都能按 R 重开。
- Canvas HUD 显示目标距离、目标与玩家耐久、锁定和悬浮状态。
- `BuiltToBreak.Build.cs` 将 Finch 构型和正式部件目录列入非 UFS 打包依赖。
- smoke 入口 `Tools/Migration/run-p2-trial-smoke.ps1` 驱动实际游戏地图：摧毁 3 目标 → 重开 → 失去玩家驾驶舱 → 再次重开。结果 `BTBTrialSmoke: PASS win, restart, loss, restart`。

## 运行时结构

```text
Source/BuiltToBreak/
├── Public/Gameplay/
│   ├── BTBPlayableGameMode.h
│   ├── BTBPlayablePlayerController.h
│   └── BTBPlayableHUD.h
├── Private/Gameplay/
│   ├── BTBPlayableGameMode.cpp
│   ├── BTBPlayablePlayerController.cpp
│   ├── BTBPlayableHUD.cpp
│   └── Tests/TrialSmoke.cpp
└── Public/Sim/BTBVehicle.h
```

```mermaid
flowchart TD
    A[Default map L_FinchPreview] --> B[ABTBPlayableGameMode::StartPlay]
    B --> C[Spawn Finch player and target]
    C --> D[PlayerController PlayerTick]
    D --> E[ABTBVehicle commands -> UBTBSimulationSubsystem -> Chaos]
    F[Mouse fire] --> G[ABTBPlayableGameMode::FirePlayerShot]
    G --> H[Range and visibility query]
    H --> I[FDamageModel cockpit damage]
    I --> J{3 targets destroyed?}
    J -->|No| K[Timer spawns next target]
    K --> G
    J -->|Yes| L[Win, press R to restart]
    M[4-second target fire timer] --> N[Range and visibility query]
    N --> O[Player cockpit damage]
    O --> P{Cockpit destroyed?}
    P -->|No| M
    P -->|Yes| Q[Loss, press R to restart]
    L --> B
    Q --> B
```

## P2 出口尚缺

| 门槛 | 状态 |
|---|---|
| 一舰端到端可玩循环 | 本次已有灰盒原型；需人工 PIE 检查键鼠与视听手感 |
| 大舰加载 ≤10 秒 | 未测 |
| 20 舰满编交火 @60 FPS | 未构造满编 AI/炮塔场景、未打包采样 |
| M10/M11 簇重建与原生路径对照 | 未测 |
| PerfCapture / MemProbe / ScreenshotDiff / Determinism | 未实现 |
| UMG ViewModel、路由、样式与关键界面 | 未实现；当前 Canvas HUD 只供试玩 |
| 音频总线与基础 SFX | 未实现 |
| 展示录制与关键截图 | 已检查 1280×720 游戏截图，演示视频待录 |
| ParityMatrix P2 行 | U01、C03、K01 部分覆盖。C01、C02、B03、U02、A01 待实现 |

## 已知实现边界

试玩射击直接应用构型耐久到驾驶舱弱点，保留构型碰撞盒直至本轮结束；没有炮塔追踪、真实部件命中解绑、碎片刚体继承、供电重注册或碰撞回调伤害。敌方只作定时命中尝试，没有移动/索敌 AI。Canvas HUD 和直接键鼠轮询不是最终 UI/统一 `FInputFrame` 架构。

## 验证记录

- `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`：BuiltToBreakEditor 编译通过，21 项 BTB 自动化 Success。
- `./Tools/Migration/run-p2-trial-smoke.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`：实际加载 `L_FinchPreview`，三目标胜利、胜后重开、驾驶舱失败和失败后重开通过。
- 另用 `-game -dx12 -RenderOffscreen -unattended -nosplash -nosound -ResX=1280 -ResY=720 -BTBTrialSmoke '-ExecCmds=Shot showui'` 运行同一测试，结果通过。检查了 `Saved/Screenshots/WindowsEditor/ScreenShot00000.png`，可见双舰、地面、HUD 和目标标记。两次运行的日志证据见 [记录](Results/2026-12-03-p2-trial/evidence.txt)。
- 键鼠手感、PIE 和打包版性能待验证。
