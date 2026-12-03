# P3 模式切换验收（2026-12-03）

本页保存 X01 探索 ↔ 攻城模式切换的自动化结果、运行时冒烟数据与复现命令。机器为 RTX 3070 621.01、32 GB、1280×720 DX12；引擎 UE 5.9.0 / CL 60738873。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-mode.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-mode.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

## 自动化

| 项 | 值 |
|---|---|
| `BTB.*` 测试 | **53/53 Success**，0 Fail，0 Error |
| 模式核心测试 | `BTB.Sim.GameModeFlow` 继续覆盖七态守卫、探索可玩性检查、失败与迟到通知 |
| 测试清单 | [tests.csv](tests.csv) |
| 回归 | 世界、天气、攻城、回收冒烟保持通过 |

## 模式冒烟

`-BTBModeSmoke` 在 `L_FinchPreview` 中启动探索世界，再切到 `L_MeridianSiege`：

| 阶段 | 实测 |
|---|---|
| 起始 | `Exploring`，探索 Stage 与玩家 Finch 有效，模式场景 1 |
| 进入攻城 | 进入前释放探索 Stage/玩家/天气/动态光照；`Siege` 时探索 Stage 无效、`ABTBSiegeStage` 有效、流送层已加载、模式场景 1 |
| 返回 | 卸载流送层并重建探索世界；`Exploring` 时新 Stage/玩家有效、攻城 Stage 与流送层为空、旧 Stage/Player 弱引用失效、模式场景 1 |
| 手动入口 | 探索中按 **M** 进入攻城，按 **N** 返回探索 |
| 冒烟总耗时 | 报告为模式切换本身的 0.08 s；完整进程约数秒（含关卡加载与着色器准备） |

原始报告见 [mode-smoke.json](mode-smoke.json)。渲染截图保存在 `Saved/BTBMode/mode-smoke-*.png`（gitignored），画面为流送进来的 Meridian 基地总览。

## 实现要点

- `ABTBWorldGameMode::EnterSiege`：Exploring → 返回 → 释放探索 → Choosing → Loading → `ULevelStreamingDynamic::LoadLevelInstance`。
- `HandleSiegeLevelLoaded`：逐帧重试查找 `ABTBSiegeStage`，初始化后切到 `SiegeOverview` 相机。
- `ExitSiege`：卸载流送层，`OnLevelUnloaded` 后重建 49 列探索世界并恢复 Exploring。
- `FGameModeFlow` 负责合法转换与单模式场景计数；世界层负责 Actor 释放和关卡装载。

## 限制

1. 未做共享服务/存档交接；攻城内的玩家自由驾驶、部署与返航仍由后续工作补。
2. 加载失败会停在 Failed，不会自动恢复探索；正式 UI 需要失败面板与重试。
3. 未与 Unity 的 `GameModeController` 运行时逐项对照。
