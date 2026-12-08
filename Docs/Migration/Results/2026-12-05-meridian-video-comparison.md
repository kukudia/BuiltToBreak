# Meridian 录像与 BuiltToBreak 对照

对照包从 `feat/runtime-flight` 的 `59111f5` 构建，路径为 `Builds/BTB-20261205-59111f5/Windows/BuiltToBreak.exe`。采用项目锁定的 UE 5.9 CL 60738873、Win64 Development 配置。GitHub 默认分支是 `main`，目前没有 GitHub Release，本次升级产物是本地试玩包。

录像为 19:16 的 `bandicam 2026-12-04 18-04-53-892.mp4`。按 15 秒抽帧通览并复核关键帧。画面显示 Meridian Airworks 的连续守波，涵盖临战、交战、返航恢复、下一波和核心失守。按键和菜单文字作为录像证据。未从这个案例判断探索、工坊和自选基地的功能覆盖，也未根据画面反推伤害公式。

| 优先级 | 录像时间与玩家体验 | 新包现状与功能缺口 |
|---|---|---|
| 高 | 00:30–01:30、09:15、18:45–19:00。基地屋顶和场地形成可见缺口，后续波次继续使用受损基地。战间出现修缮报价，最后显示核心失守。 | 舰体命中、断裂和核心扣血已接入。当前地图是固定关卡资产，核心按数值扣血，爆炸地形编辑走探索 Stage。攻城缺少基地模块与场地的持续破坏、支撑重算和按受损状态报价修缮。见 [基地伤害](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp#L1385)、[爆炸地形入口](../../../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp#L910) 与 Backlog C01-7、S01-3/7。 |
| 高 | 00:30、02:45、07:15、11:30。可见自由视角提示、不同关注舰及 PILOT/GUIDANCE 状态，能靠近交火局部观察。 | 正式 Meridian 从预放镜头观察，现有键盘动作是部署和开波，缺少切换观察对象、自由镜头和与之联动的舰船状态。真实驾驶接管触发方式需单独复现。见 [攻城镜头](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeGameMode.cpp#L85)、[攻城输入](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeInput.h) 与 U01-16。 |
| 高 | 01:30、03:00、05:15、13:15、19:00。画面给出敌我名牌与血条、击杀和待结收益、恢复倒计时、移动检查，以及独立失败面板。 | 新包有阶段、波次、金币、核心百分比、舰数、命中/爆舱计数和返航结算。缺少按舰显示的状态、带双方身份的战报、可读的阶段倒计时和失败统计。见 [攻城 HUD](../../../Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp#L135) 与 U01-1～6、U01-16。 |
| 高 | 07:45–08:30、09:30–10:30。波内龙卷从预警转为 ACTIVE，与交火并行。15:00 附近有大批金色掉落标记。 | 探索已有天气，Meridian 缺少波内天气及其与波次结束的联动。攻城已有残骸转换、货舱和入仓计数，缺少录像中的世界掉落提示。掉落来源、数量和天气对结算的实际约束需要受控复现。见 T01-1、U01-17。 |
| 中 | 09:15、11:00。战间在对应机库打开 MANAGE / DEPLOY，可见独立舰船部署面板。04:45、08:15、11:30、14:30 出现不同敌舰及精英标记。 | 已有四座机库、按舰型净空判定和部署费用。当前从主菜单带入一种守卫构型，缺少按库查看和更换编成的管理面板。已实现精英/集群波次规则，攻方仍以 Raider 为单一注册名，缺少录像中的敌舰阵容差异。见 [机库和波次](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp#L97) 与 S01-5/6、S02。 |
| 中 | 02:30–05:30、06:15–06:45、14:45。推进面板有 MAIN/VECTOR/HOVER、每台推力及 PWR，诊断面板能按阵营筛选状态。 | 推进和供电已接入，正式攻城缺少逐台输出面板、F1/F2 工具抽屉和状态投影。见 U01-7/8/15。 |
| 中 | 00:30–01:30、08:15、18:15。推进喷焰、持续火光和烟柱、飞散碎块使玩家能分辨推进、受击和毁伤。 | 包内实战能看到射线、爆舱反馈和碎片。持续损伤特效、逐台推进器喷焰和录像中的可读度仍有差距。见 U01-9、C01-6。 |

Win64 编译、Cook、Stage、Pak 和 Archive 成功，IoStore 清单确认五张正式地图均入包。新包在 D3D12 SM6 下从 `L_MeridianSiege` 运行 `-BTBSiegeSmoke -BTBSiegeLiveCombat`，两艘 Finch 出库，实际记录 42 次守卫命中、两次驾驶舱爆炸、两艘敌舰击毁和一次返航结算。脚本在第二波注入核心伤害以测试判负，所以这段运行结果仅支持判负状态可达。对应的包级报告、日志和出库/交战截图在 `Saved/VideoComparison/`。

后续进展（2026-12-05 当前源码，旧对照包未重打）。[Meridian 波内天气](2026-12-05-siege-weather.md) 已从正式菜单 PIE 验证预警、ACTIVE、无敌机时等待事件结束及下一波结算。掉落信标与名称数量已在攻城 HUD 显示。基地模块部署和破坏的验证见下文。

掉落验证使用 `./Tools/Migration/run-p3-salvage.ps1 -Engine <UE 5.9 Engine> -Render`。Standalone DX12 夹具通过，生成 17 处掉落、2 件特殊部件、84 枚金币，完成 2 次交付并写盘。截图 `Saved/BTBSiege/salvage-smoke-bff17b83-385c-414c-894e-b26c0a25fca8.png` 可读到同一残骸上的金币和部件标签，文字分行避让。正式入口的双波回收通过 `BTB.Editor.WorldEntry` 自动化。遮挡、生成瞬间和 Unity 动画未逐项对照。

Unity 固定基线的 `Assets/Siege/Construction/Examples/MeridianAirworks.json` 经 UE `BTBMigrateDesign -Base -Input=<Unity JSON> -Output=<UE JSON> -nullrhi` 导入并重读。对照全部 612 个部件的顺序、ID、尺寸、位姿和入口，另核对地基及核心 `example-3-core`。四座机库全部识别。将核心改为不存在的 ID 后，命令返回失败并给出原因。

正式 Meridian 现从构型生成 608 个模块和四座机库。正式菜单的 `BTB.Editor.WorldEntry` 运行向核心的视线检测，确认屋面遮挡。向拦截模块注入致命伤害后，其可见面与碰撞关闭，核心耐久保持，两波结算后同一模块仍缺失。60 项 NullRHI 自动化通过，日志为 `Saved/Logs/CI-c1dfde0a-8f44-4f3e-8ee0-61a49949adbc.log`。最终材质保留调整另用 `./Tools/Migration/run-p3-siege.ps1 -Engine <UE 5.9 Engine> -LiveCombat -Render` 验证。报告与截图位于 `Saved/BTBSiege/siege-smoke-5504ca0b-9abf-4658-9b19-4a7c29653685.*`。截图可见原核心顶盖标色和机库外观。本次判负使用脚本注入核心伤害，攻击节奏、攻城地形、坍塌和修缮待验。

战间修缮现显示在攻城 HUD。正式菜单 PIE 验证起始 6000 币、战斗中拒绝修理、屋面损伤跨两波存在，以及战间扣除报价 36 币并恢复模块表面和碰撞。再次点击不扣费。60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-62c16473-4cca-4fb1-b025-86456f0e6496.log`。Standalone DX12 LiveCombat 按新起始金额通过，报告为 `Saved/BTBSiege/siege-smoke-6fb11425-cfdb-4a5d-8324-b9e849f0b121.json`。修缮界面画面、占位拦截、自然交战造成的损伤和 Unity 实时报价仍待对照。

主菜单现单独列出四座源示例基地与通过校验的工坊基地。正式菜单 PIE 从实际下拉框选择 Twin Foundry 后进入攻城，生成 73 个模块及两座机库。注入核心伤害后触发重试，仍生成 Twin Foundry，核心恢复并从 6000 币开始。UE Editor 构建和 60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-be6dc449-b397-4474-8c93-4a40b66c0280.log`。

Meridian 现可用 Tab 或 HUD 按钮依次观战存活盟友、敌舰和全景，V 进入或退出自由相机。正式菜单 PIE 验证切舰、自由相机移动与复原、敌舰失效时回到全景，以及从败北面板重试同一座基地。UE Editor 构建与 60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-bdb4af67-d330-4498-b1a1-2b4eb159b5dd.log`。Standalone DX12 LiveCombat 截图确认观察舰名称和 AI 状态、舰体和核心精确耐久、交战计时、CLEAR 与独立败北面板：`Saved/BTBSiege/siege-smoke-99b6888d-189a-4ce0-84b4-f88c103a0347.{focus,clear,defeat}.png`。舰船接管、返航计时、多舰型编成、攻城地形和坍塌仍待对照。

攻城场地现按所选基地的地基范围生成有限浮空岛。正式菜单 PIE 让一颗物理流星落在基地地基内，确认弹坑的碰撞面跨两波降低。战间修复同时恢复屋面和地基，扣款仍为屋面的 36 币。60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-c1b9ecfd-fd79-4295-afd1-39d07d366b17.log`。Standalone DX12 LiveCombat 在新岛面完成交战和返航，报告 `Saved/BTBSiege/siege-smoke-c4c9d1a6-4373-4614-aa0f-dd2a41b5cd67.json`。爆炸和攻城环境自发产生的弹坑待分别验证，失去支撑后的坍塌待实现。

攻城在模块毁坏或地形发生变化后重算支撑。正式菜单 PIE 在已修复的 Meridian 地基上布置两块原版模块，移除下方体素后确认两块组成一个物理刚体，原位模块隐藏并解除碰撞。旧构型中原先没有地锚的装饰保持原位。60 项 NullRHI 自动化通过，日志为 `Saved/Logs/CI-995af653-9428-4159-b469-ac41a624cc17.log`。机库壳和整座基地自然坍塌尚待验证。

正式攻城 HUD 可在空机库切换适配的样本和工坊舰型。正式菜单 PIE 先部署原货舱载具，两波之后在第二座重型机库选择并购买 Finch。选型不扣款，部署扣款并占用该泊位。原载具仍能完成货舱结算。60 项 NullRHI 自动化通过，日志 `Saved/Logs/CI-6e3e5251-b713-410a-a2d2-6f6dc9e5699f.log`。已出舰换装、预览和两种舰型同波交战尚待验证。

返航现在在 HUD 显示独立的 60 秒 RECOVERY 时限和 15 秒逐舰 MOVEMENT CHECK。正式菜单 PIE 验证进入返航后先启动时钟、后结算奖励，进入战间停止计时。UE Editor 构建和 60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-df5a5467-0efb-48fc-8371-037b748e0840.log`。Standalone DX12 LiveCombat 复核 CLEAR 同帧的计时，见 `Saved/BTBSiege/siege-smoke-36cd2612-341c-4643-a0d4-d3f0b4e20ea6.clear.png`。超时和停滞由 PhaseClock 自动化覆盖，正式地图未制造超时。

默认敌舰编成已替换为 Unity Combat.asset 指向的 Finch、Pike、Manta。正式菜单 PIE 通过 HUD 轮换后选择 Manta，确认两波生成 2 艘和 3 艘 Manta，并正常结算。UE Editor 构建及 60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-647e78b3-4d72-455e-8e82-5e869f4aea68.log`。Standalone DX12 LiveCombat 实际摧毁两艘 Manta 后归队，报告 `Saved/BTBSiege/siege-smoke-f2ebfde1-16a2-478b-9220-e0dbfe09d74e.json`。UE 同屏上限为 4，精英波按块数选择 Pike。正式地图的蜂群并发与精英波待继续采样。

观战时双击已出库的盟友舰船可接管，Tab 回到全景。HUD 区分 PILOT、GUIDANCE 和 AI。正式菜单 PIE 通过与鼠标路径共用的接管入口验证第一次点击不接管、双击敌舰无效、双击盟友转移视角与控制，以及 Tab 恢复全景。60 项 NullRHI 自动化通过，日志为 Saved/Logs/CI-d036895c-9989-44a4-9895-9d3de2e4fafb.log。该测试直接调用接管入口，实际鼠标拾取和飞行体感仍待 DX12 手动验证。

点选机库或按对应数字进入泊位预览。预览与正式部署使用同一停泊位置。正式菜单 PIE 验证打开和取消预览不扣款，确认后才生成守卫、扣币并关闭预览。UE Editor 构建和 60 项 NullRHI 自动化通过，日志为 Saved/Logs/CI-25898105-7678-4fc9-bb93-bcbac4121d41.log。泊位预览的 DX12 画面及已部署换装待验。

战间可预览并换购已停泊的备用舰。正式 PIE 验证取消恢复原舰，确认同价健康舰换购后编成数量与余额保持。60 项 NullRHI 检查通过，见 Saved/Logs/CI-20e3d3a0-412f-48b9-95d6-d9cc8ba249a4.log。回收主舰及受损折价未做实战换购对照。

参照用户提供的 12:00–15:45 原版拼图，正式攻城在友舰、普通敌舰及精英上方显示按阵营着色的名牌。220 m 内按视角可见性显示，80 m 内或当前关注舰补充耐久数值。DX12 LiveCombat 的 Saved/BTBSiege/siege-smoke-ddb94240-2760-4ae1-a78a-21dfe1a315cd.focus.png 显示盟友与敌舰名牌，.burst.png 确认被摧毁的目标名牌移除。同轮 UE Editor 构建和 60 项 NullRHI 自动化通过，见 Saved/Logs/CI-4cbe86a0-c834-4490-9df5-0683f39015da.log。精英与密集遮挡待场景实测。

参照 12:15 和 13:15 原版画面，在右侧观察面板下方显示最近 5 条击杀，含攻击者、被击毁舰和待结奖励。DX12 LiveCombat 截图可见 Finch 对两艘 Manta 各生成一条 +120 PENDING，见 Saved/BTBSiege/siege-smoke-76d97cd7-4fe0-49ed-827c-6d0b2f970f84.clear.png。60 项 NullRHI 自动化通过，见 Saved/Logs/CI-4c2cf4f9-9d2e-4033-83fb-98bb390f96a7.log。窄视口、中央玩家击杀提示和工具面板让位待做。

参照 15:00–15:45 原版画面，攻城的 F1 推进器抽屉显示焦点舰和控制状态、MAIN/VECTOR/HOVER 页签，以及逐台当前推力、额定推力和供电比例。Standalone DX12 实战使用 `Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render -CapturePropulsion`，确认 Finch / AI 的 HoverThrusterBig 行显示 153 / 1600 N、PWR 100%。截图见 `Saved/BTBSiege/siege-smoke-5ed67731-91c7-459a-b21d-9c0ef33681bf.focus.png`。UE Editor 构建及 60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-6505a519-fe68-4c69-8827-e84d817eedf3.log`。采样由脚本打开抽屉，正式入口实键、切页、失电与无焦点空态待验。

参照 14:45 原版画面，攻城接入 F2 六项诊断、全体/友舰/敌舰筛选及全部关闭。Standalone DX12 LiveCombat 加 `-CaptureDiagnostics`，截图确认 FRIENDLY、开关状态以及 Finch 供电范围和节点连线，见 `Saved/BTBSiege/siege-smoke-4d31debd-23ba-4f31-baa3-c32c920b2a36.focus.png`。UE Editor 构建及 60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-1d1cf57d-ee08-4442-a8f1-ac4030ab23e6.log`。其中载具测试确认关闭两台发电机后，Finch 13 个悬浮推进器保留额定值，当前力与供电均为零。异常标签和敌舰过滤的场景截图待验。

DX12 实战确认敌舰没有名牌时显示屏内定位框或屏外箭头，击毁后立即移除相应标记。见 Saved/BTBSiege/siege-smoke-868e2a6d-35a6-44a7-8ef7-d64e121b2731 的 focus 与 burst 截图。60 项 NullRHI 自动化通过，见 Saved/Logs/CI-a5edfacd-3bc2-48ca-844e-0ede27dede02.log。后方、精英与多目标聚合待画面复核。

Standalone DX12 实战加 `-CapturePlayerKill`，通过与鼠标共用的入口接管 Finch，再由实际致命命中触发中央 Manta DESTROYED / +120 PENDING。同场舰队战报两条，个人计数只有 KILLS 01，见 Saved/BTBSiege/siege-smoke-3879f4d3-2e15-40b7-b452-97cf7f7ad41d.burst.png。60 项 NullRHI 自动化通过，见 Saved/Logs/CI-8b2aff81-e28f-4aea-a2a0-55ea7470b060.log。队列溢出未实测。

Standalone DX12 实战加 `-CaptureJets`，低角度确认友舰 Finch 和敌舰 Manta 的悬浮喷焰贴合舰体下缘。focus 同时可见 REAR 81 m，补验后方敌舰提示。证据为 Saved/BTBSiege/siege-smoke-4e82cb3f-41cf-4ca5-b5c3-2ddc886b1f97.focus.png。60 项 NullRHI 自动化通过，见 Saved/Logs/CI-35b0ada2-dd64-4540-ae4e-11e144934685.log。主推与通用喷焰及停泊后画面待验。

参照原版 14:45–15:45 的诊断与战斗画面，F2 使用原版五张状态图标。Standalone DX12 LiveCombat 加 `-CapturePartStatus`，通过正式受击与供电 API 让焦点 Finch 受损、短时切断发电，截图确认黄色受损盾与红色失电闪电显示在舰上部件位置。证据见 `Saved/BTBSiege/siege-smoke-333f17fe-8d66-44ed-bace-189df8d80e64.focus.png`。UE Editor 构建及 60 项 NullRHI 自动化通过，见 `Saved/Logs/CI-313739b3-4f47-4a55-b28b-9f2d002f06c2.log`。断连、低供电与留在原位的破损部件画面待验。

载具已接入原版方块和悬浮控制器状态灯规则。DX12 LiveCombat 加 `-CaptureLamps` 看到 Finch 发电机的青色双灯（`Saved/BTBSiege/siege-smoke-63fb1158-e5c0-4002-a2cc-f1b59680b380.focus.png`）。叠加 `-CapturePartStatus` 的断电采样确认双灯熄灭（`Saved/BTBSiege/siege-smoke-1c4c3e55-b5dc-47b0-be3c-ec07e234428d.focus.png`）。材质用 `-run=BTBBakeStatusLamp` 补建，车辆 Details 提供替换材质及调节灯光强度的入口。构建与 60 项 NullRHI 自动化通过（`Saved/Logs/CI-b79acca4-3a0f-4a13-ab4f-2a6fe7c60c2a.log`）。采集和悬浮灯的颜色切换待单独取景，维修容器任务依赖 R02。

建筑工坊新增据点驻军面板。正式主菜单 → 工坊 PIE 验证从敌机库复制守军、保存坐标和激活距离、拒绝无效高度并保留原文件，以及禁用后重开仍可编辑。Editor 构建与 61 项 NullRHI 自动化通过，见 Saved/Logs/CI-7d8a941a-b9a2-4d2d-a552-6d7e7bcf78ca.log。

正式探索 PIE 验证工坊据点的守军停泊、激活、休眠、保留驾驶舱耐久，以及击败后跨流送重访不复活。爆破据点货舱所得 23 枚金币经正式吸附入舱并随返航交接写盘，测试将实际掉落移至载具附近。DX12 探索烟测确认距离、剩余/总数、炮台数和准星，截图为 Saved/BTBWorld/world-smoke-7ebbbe2b-3778-4434-a051-283b397f5e53.opening.png。Editor 构建及 61 项测试通过，见 Saved/Logs/CI-a92cbf9c-b3cd-4838-855e-eccdc0c2b767.log。实键交战未采样。

正式探索 PIE 验证体素支撑。挖地前样本建筑仍固定在地基，挖除地基后从固定碰撞中移走失撑模块，并生成 Chaos 刚体。UE Editor 构建及 61 项 NullRHI 自动化通过，见 `Saved/Logs/CI-8219ae45-fbfa-42a8-8e97-877679000634.log`。原版 00:30–01:30 的攻城镜头仍用于后续核对可见缺口、坍塌范围和跨波次保留。
