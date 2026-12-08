# 正式入口与烟测覆盖核对

核对范围：当前 checkout 的正式菜单、地图、GameMode、包配置，以及 [Tools](Tools.md) 与代码中可定位的玩法烟测。已接入表示能沿无烟测参数的正式路径调用；通过烟测不代表正式入口或玩家操作已经验收。旧包的证据仅对应当时构建。

| 烟测或工具 | 正式路径 | 未覆盖或仅用于测试 |
|---|---|---|
| Menu / Trial | 默认地图 L_FinchPreview；构型选择、工坊、探索、攻城、试炼、暂停与继续 | 试炼测试编排、加速、录像和截图；试炼与探索/攻城是不同模式 |
| Build Workshop | 主菜单和 L_BuildWorkshop；四类目标、网格、预览、热栏、编辑、撤销及存档 | 隔离目录、预设点击/放置序列和捕获；建筑/基地能在工坊编辑不等于可部署到探索或用于攻城 |
| World / Mode | L_Exploration 与攻城正式地图；流送、挖填、切换后释放与重建 | 自动传送、表面探针、固定采样点；用户建筑流送未接入 |
| M9 / Navigation | 正式探索远距巡逻和抽象切换；生产路径已有导航查询 | 强制距离、障碍实验夹具、采样与缓冲诊断；完整 Unity 导航对照未验 |
| Weather | 探索有天气调度、警示、灾害及地形影响；探索与攻城往返维护天气时钟 | 强制事件是测试；攻城波次的天气目标未接入，Stage 仍传入固定的目标完成条件 |
| Siege / LiveCombat | 正式菜单或探索进入 Meridian；机库部署、炮塔作战、断裂、脱离、返航及判负 | 独立烟测 GameMode、两舰编排、脚本击毁/基地伤害、截图；Unity 的自选基地待移植 |
| Salvage | Meridian 启用回收、货舱恢复、采集、归队写盘；正式入口自动化覆盖连续两波与损坏文件重试 | 注入掉落、传送敌舰、固定概率只用于测试；探索拾取返航仍待移植 |
| Collision / Fracture | 生产载具共用接触伤害、动力与断裂；探索和攻城已接入 | 强制撞击、批量同帧断裂和性能极值是诊断；Unity 爆炸断边、冲量及爆炸伤害仍未迁移 |
| Perf / L1 / Soak / AudioAudit / MemProbe / 录制与截图 / 确定性 | 生产系统与基准共用仿真、渲染或音频实现 | 压测舰队、测试地图、命令行注入和原始报告属于开发工具，无玩家入口要求 |

驾驶舱爆炸是本次确认并修复的错位：旧的光环只在 BTBSiegeStage，飞行试炼有独立音效，正式探索没有绘制。现由 ABTBVehicle 在武器命中或物理接触伤害提交后触发一次，世界批次负责保留效果，攻城继续单独处理残骸、回收和战果。源 Cockpit Prefab 为 10 米半径；本次连接的是 UE 的光环、火花和声音，不改变伤害模型。

## 本轮验证（2026-12-04）

- UE 5.9 Preview 2 的 `Tools/CI/verify.ps1` 完成编译，59 项自动化通过。`BTB.Editor.WorldEntry` 从正式入口回到探索后验证致命命中生成半径 10 米的光环，重复命中只触发一次。日志位于 `Saved/Logs/CI-0e388eff-3c92-4f17-b0bc-86fb7b77c6d8.log`。
- UAT 的 `BuildCookRun -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive` 成功，产物位于 `Saved/ProductionSmokeAudit/Windows`。包内包含默认 Finch 构型及零件配置。用打包程序的默认地图运行 `-BTBMenuSmoke`，主菜单进入试炼后能暂停并继续，继续时仍为同一载具。
- 同一打包程序在 DX12 下运行 `L_MeridianSiege -BTBSiegeSmoke -BTBSiegeLiveCombat`，记录 42 次命中、2 次驾驶舱爆炸和 2 个残骸。已检查截图中的橙色光环与火花。原始文件位于 `Saved/ProductionSmokeAudit`，包括 `packaged-menu.log`、`packaged-siege.log`、`packaged-siege.json` 和 `packaged-siege.burst.png`。
- 打包攻城使用烟测编排。正式探索的致命命中由 Editor 自动化验收。打包验证关闭了声音，音效的实际听感与无参数进入后手动摧毁驾驶舱仍待验收。
