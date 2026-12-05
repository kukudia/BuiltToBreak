# 推进器喷焰资产

用于 UE 5.9 Win64/DX12 的载具喷焰。以 Meridian 观察镜头的约 18–100 m 为制作基准。一个喷口使用三张交叉面片、一个加色材质，无碰撞、贴图、动态灯或独立 Actor。网格枢轴在喷口，本地 +X 朝排气方向。完整推力下基准长度为 300 或 440 cm，50 ms 采样实际推力并按比例缩放。

原版六种推进器 Prefab 和 15:00–15:45 截图用于核对喷口数量和相对方向。UE 网格与材质由项目代码生成，无外部纹理或模型。因为 UE 目前的舰体用方块代理，喷口位置按代理外缘调整。主推小型有 2 个喷口，大型 4 个。通用各 2 个，悬浮各 1 个。

可在 `Content/BTB/Vehicles/FX` 编辑 `M_ThrusterJet` 的颜色和亮度，并在载具 Details 的 Vehicle | Visual 调整替换网格及长度倍率。新 checkout 如需从源码重新生成，先保留已有可编辑资产，再用 `UnrealEditor-Cmd.exe BuiltToBreak.uproject -run=BTBBakeThrusterJet -nullrhi -unattended` 补烘焙缺少的资产。

用 `Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render -CaptureJets` 生成低角度采样。DX12 已核对 Finch 和 Manta 的悬浮喷焰，见 `Saved/BTBSiege/siege-smoke-4e82cb3f-41cf-4ca5-b5c3-2ddc886b1f97.focus.png`。主推和通用构型、停泊后的画面及大编队帧成本待采样。
