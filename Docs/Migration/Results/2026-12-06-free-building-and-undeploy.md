# 自由建造占地与取消部署

源提交 `80f5de7d`，行为依据固定基线 `a07efb53`。工坊已有建筑和基地空地吸附；此次补齐实际编辑后的自动占地和正式攻城的取消部署退款入口。

主菜单进入 **Build Workshop**，打开建筑或基地，在旧占地外放置模块。地面预览和保存都按旋转后模块的整格边界计算，四周默认留一格。撤销和重做同步保存。打开旧构型不会改写文件，更新占地也不会平移模块或驻军。

主菜单进入 **Meridian Airworks**，部署后在战间 HUD 点击对应舰位的 **Undeploy**。退款是购买价减去当前修缮报价，最低为零。操作清理舰体和所属碎片，重复点击不能重复退款。采集舰必须空舱且机器人已归队，取消后重新部署所选采集舰才可开波。

```mermaid
flowchart LR
    A["FBuildWorkshop::Autosave"] --> B["FDesignFoundation::FromModuleBounds"]
    B --> C["FBuildLibrary::Save → 会话同步"]
    B --> D["ABTBBuildStage::UpdateFoundation"]
    E["ABTBSiegeHUD::NotifyHitBoxClick"] --> F["ABTBSiegeStage::UndeployDefender"]
    F --> G["FSiegeMatch::TryExchange → RemoveDockedDefender"]
```

源码：[工坊保存](../../../Source/BTBRuntime/Private/Build/BuildWorkshop.cpp)、[战间 HUD](../../../Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp)、[攻城编队](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)。

Win64 Development Editor 构建及 `BTB.Build.AutoFootprint` 通过。测试从旧档打开，在负坐标空地增加模块，确认真实文件的占地随放置、撤销和重做变化，同时保留原模块身份和位姿。日志为 `Saved/Logs/AutoFootprint.log`。

`BTB.Editor.SiegeSceneHangar` DX12 PIE 通过。从正式菜单进入 Meridian，部署 475 币的 Finch，注入 10 点损伤后通过 HUD 退款 474 币，泊位清空，重复命令余额不变。已确认完整舰的报价等于购买价。日志为 `Saved/Logs/SiegeUndeploy-DX12.log`。有货采集舰、战斗阶段拒绝和碎片清理尚未单独实测。

透明无投影顶棚和固定基线的部署占地上限仍待核对。实际鼠标输入和 UE／Unity 画面对照未运行。
