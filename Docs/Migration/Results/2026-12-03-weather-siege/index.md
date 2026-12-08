# P1 Siege/天气调度核心结果（2026-12-03）

## 范围

纲领 §2.5 第 6 步要求的 Siege/天气在 P1 只移植不依赖 Actor、舰队与 UI 的调度核心，完整场景保留在 P3。

- [FWeatherDirector](../../../Source/BTBRuntime/Public/Weather/WeatherDirector.h)：波次抽取、预警、事件时长、流星与龙卷生成请求。
- [FPhaseClock](../../../Source/BTBRuntime/Public/Siege/PhaseClock.h)：准备期、战斗/返航时限、逐舰停滞判定。

## 验证

`./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`，新增 `BTB.Weather.Director` 与 `BTB.Siege.PhaseClock`。

| 测试 | 关键断言 |
|---|---|
| `BTB.Weather.Director` | 概率 0 不出事件；预警 15 s 内不生成；流星开始时间 15 s、结束 55 s，龙卷结束 75 s；15.29 s 不生成、15.31 s 生成；剩余不足 1.7 s 不生成；流星半径 ≤42 m、发射高度 +85 m、下落 −50 m/s、水平 36 m/s、角速度 2 rad/s、尺寸 1.6–3.8、质量 = 尺寸×65；龙卷每次事件只生成一次；探索间隔期间事件阻塞新波次但计划仍推进；Clear 清空事件与随机流 |
| `BTB.Siege.PhaseClock` | 准备期不占战斗时限（3 s 准备 + 5 s tick → 战斗剩余 177 s）；暂停不推进；战斗时限到期返回 true；阶段切换重置时限与逐舰记录；返航 60 s、超时以 `ShipId=INDEX_NONE` 上报；停滞 15 s、位移 200 cm 重置、199 cm 不重置；死亡/未引导舰跳过；多舰取最小剩余窗口；BeginBattle/Reset 恢复初始状态 |

## 边界与偏差

- 随机流用 `FRandomStream`，与 Unity `System.Random` 序列不同：同种子不会得到同一事件类型或同位流星。测试按类型**发现种子**再验证行为；跨引擎对照只比时序与条件。
- Unity 的 `UnityEngine.Random.rotation` 用于流星初始旋转，与玩法随机流无关；UE 端由调用方决定表现，核心不输出旋转。
- 未覆盖：龙卷本体与视觉、流星实例化与销毁、波次导演、舰队部署/返航、`MeridianSiegeTest` 场景、Unity 运行时对照。
