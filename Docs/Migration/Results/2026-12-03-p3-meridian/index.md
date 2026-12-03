# Meridian 场景验证（2026-12-03）

UE 5.9 CL 60738873 重载并保存关卡成功。阶段代码自动化通过 42/42 项，NullRHI 攻城冒烟通过。加入晨景灯光后，以 DX12、1280×720 重跑真实首波对战和返航，检查了运行截图中的天空、雾、基地及舰艇。此次未做打包或性能采样。

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render
```

DX12 序列确认四座机库、两艘 Finch 出库、击毁两艘敌舰、两艘 Finch 归位、一次结算至 2,640 币，以及次波核心判负。[原始报告](siege-dx12.json)。
