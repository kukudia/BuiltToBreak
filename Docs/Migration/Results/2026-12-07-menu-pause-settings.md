# 主菜单暂停与设置（M01）

本轮补齐暂停菜单与设置持久化，接续 [主菜单迁移](../../Feature-Backlog.md) 的 M01。Unity 侧对应 `PauseMenu`：暂停时保存时间/音频/输入/建造/镜头状态，面板提供 Resume、Restart（探索/攻城）与 Main Menu；UE 按现有 `ABTBWorldGameMode`/`ABTBWorldPlayerController` 结构实现同等入口。

## 暂停覆盖层

- 新增 `UBTBPauseWidget`（C++ Slate 灰盒）：RESUME / RESTART / MAIN MENU，覆盖层内 Esc 也可恢复。
- `ABTBWorldPlayerController` 的 Esc 由直接返航改为切换暂停：`SetPause(true)`、`FInputModeUIOnly`、显示光标；恢复时还原游戏输入。
- 暂停期间控制器保持 tick（`bShouldPerformFullTickWhenPaused`），保证 Esc 能关闭覆盖层。
- 行为变化：Esc 走暂停→Main Menu，与 Unity `PauseMenu` 一致；`P` 仍直接结算返航。

## 重开

- `ABTBWorldGameMode::RestartFromPause`：
  - 探索：先 `SettleExplorationCargo` 写盘，再用当前构型重开探索。
  - 攻城就绪：复用 `RestartSiege`（结算后重载攻城）。
- `ABTBWorldPlayerController::RestartFromPause` 先恢复输入与世界，再调用游戏模式。

## 设置持久化

- `UBTBGameSettings`（`USaveGame`，槽 `BTBSettings`）保存 `MasterVolume` 与 `MouseSensitivity`，读取时钳制范围。
- 主音量通过 `BTBAudio` 的 Master 总线增益应用：`UBTBGameSettings::Apply` 优先取 GameInstance 的 `UBTBAudioSubsystem` 并 `SetBusGain(Master)`，`ApplyBusGains` 同步 Master 子混音；没有音频子系统时退回音频设备的 transient primary volume。主菜单与世界控制器在启动时加载并应用。
- 鼠标灵敏度乘到探索相机、攻城自由镜头（`ReadBTBSiegeActions` 的 look delta）与试炼相机的鼠标转向增益；暂停面板的 VOL-/VOL+/LOOK-/LOOK+ 即时保存并刷新读数。
- 设置面板为灰盒按钮，没有滑条/总线细项选择；工坊相机仍用固定增益，手柄输入未逐项验证。

## 自动化

`BTB.Editor.PauseMenu`（`Saved/Logs/PauseSettings.log`）：

- 暂停打开/关闭与世界 `IsGamePaused` 一致；
- 覆盖层内 Resume 恢复；
- 打开后触发 RESTART，等待新的探索世界就绪（车辆存在、未死亡、无暂停）；
- 调整音量/灵敏度后重新加载设置断言持久化，并校验暂停读数、控制器灵敏度与 Master 总线增益；测试结束前写回原值。

全量 `BTB` 套件连续通过（`Chronology-FullSuite.log`，93 项）。

## 未完成

- 菜单/暂停面板的布局与美术画面尚未与 Unity 对照；面板是 C++ Slate 灰盒。
- 设置页只有音量与灵敏度步进按钮，没有滑条、音频总线或画质细项；画质仍走主菜单的 `UGameUserSettings` 预设。
- 音量/灵敏度已按代码路径覆盖探索、攻城自由镜头与试炼相机；手柄输入与工坊相机未逐项验证。
