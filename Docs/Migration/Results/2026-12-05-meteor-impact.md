# 探索流星命中与残留

UE 5.9 Preview 2（CL 60738873）在本地源码 checkout 中运行 `./Tools/Migration/run-p3-weather.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render`。正式探索地图的 Standalone DX12 夹具通过。开场生成的受控测试流星不受重力，撞击实际地形，撞击位置的原表面不再阻挡射线。事件结束当帧回收八颗在途流星，保留撞击后的刚体，后者在观测到撞击后 5.04 s 自动销毁。龙卷预警、进行和结束的原有夹具断言继续通过。

流星的地形球形破坏只作用于探索的体素地形，使用半格深度、至少 1.5 格半径和 200 能量作为当前 UE 参数。舰体仍由通用物理碰撞处理。Unity 固定基线 `a07efb5` 的流星脚本提供了无重力飞行和 5 s 物理残留依据。拖尾、撞击粒子、音效、镜头震动和 Unity Play Mode 对照尚待验证。Meridian 共用流星 Actor，攻城地形破坏另见 S01-3。

日志 `Saved/Logs/P3Weather-bdfdd5eb-04a1-4972-8988-e5ee52af5bcf.log`。夹具报告 `Saved/BTBWeather/weather-smoke-b2f60bfc-5184-4c45-8c31-5c670516ed1a.json`。

UE Editor 构建与 60 项 NullRHI 自动化全部通过，日志 "Saved/Logs/CI-652d1375-0924-4ade-9a9a-91bcd78aa035.log"。
