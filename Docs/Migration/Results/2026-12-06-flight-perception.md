# 自主舰远场感知

排期 `1d84849c`；行为依据 `a07efb53` 的 `NavigationPrediction`、`VesselNavigation` 和 Unity 的远场感知验收记录。正式消费入口为主菜单 → 探索的据点守军，以及主菜单 → 攻城的波次攻击舰。

飞控每舰最多每 0.5 s 刷新一次周向 Chaos 查询，追踪目标改变时立即刷新。探测距离按 80 m、8 倍舰体水平最长边和 10 s 航程中的最大值计算，最多 160 m，采集包含额外 24 m；使用刚体包围盒、中心点速度及角速度。超过 8,192 项预算时丢弃观测并发出停车指令。远场沿最多四段航线预读，运动外推限制在 3 s、24 m 和 8 m 旋转扩张；横穿风险触发提前限速。近场将 3 s 分成 12 段连续相对扫掠，依次尝试保持、40% 速度、等待和侧绕。静态路径继续由原有世界扫掠及升降／A* 控制；动态侧绕仍需通过其静态净空检查。预测仅输出指令，实际转向与制动受供电和推进能力约束。

UE 5.9 CL 60738873：在用户 checkout 的 Win64 Development Editor 构建通过。DX12 运行新增的 `BTB.Editor.FlightPerception`，1/1 通过。它打开正式探索地图，在 PIE 的隔离 Finch 旁放置真实 Chaos 刚体，通过生产入口核对约 45 m 横穿减速、约 16 m 横穿让行、更快同向物体不触发刹车，以及排除追踪目标。只运行本轮新用例。结果来自 `Saved/Logs/Chronology-FlightPerception.log` 的自动化完成记录与进程退出码 0。

夹具验证感知和输入指令，未验证自然波次实航、制动距离、规模性能、Unity 画面对照或后续 `03ac9ecc` 会车规则。UE 近场只对可动体和运动威胁做相对扫掠，静态障碍保留更精确的既有几何检查；未移植 Unity Lab 调试面板。

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject).Path -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Editor.FlightPerception' '-TestExit=Automation Test Queue Empty' '-log=Chronology-FlightPerception.log'
```
