# Meridian 部署、开火与爆炸

Unity 基线 `a07efb53` 的 MeridianSiegeTest 场景序列化了两艘守卫舰并自动开首波。手动部署入口是 `SiegeDeploymentView`，通过 `TryDeployAt` 提交所选构型及库位。UE 正式入口由玩家先选 Design，进入固定基地后点击机库或 Auto-deploy，再点击 Start wave。按键快捷方式同步可用。

`BTB.Editor.WorldEntry` 在当前 checkout 从生产下拉框选择工坊 Design，经按钮进入探索和 Meridian。测试触发 HUD 的点击回调，确认无舰开波报错、正常部署只扣一次费用、开波后进入 Battle，并验证离场处理。完整 `BTB.*` 58 项通过。实际鼠标定位、焦点和声音未做人工验收。

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render
```

UE 5.9 CL 60738873 DX12 Standalone 在正式地图用 Finch 部署两艘守卫舰，实测 42 次命中、2 次驾驶舱爆炸、2 个新残骸刚体、两舰返航和一次结算。画面中可见命中线束、橙色爆炸光环及无文字重叠的机库 HUD。 [原始报告](live-combat.json)

UE 提交尚未覆盖 Unity 爆炸链式伤害、机库替换和自选基地。光环半径沿用 Unity 驾驶舱 Prefab 的 10 米。

Unity `Turret.cs` 在识别目标后才请求负载。UE 通过同一车辆模拟网络判断炮塔电量。Finch 测试在首个固定步供电后启用四门炮塔，关闭两台发电机则全部停火，恢复发电后四门炮塔重新可用。加入供电门槛后的 DX12 LiveCombat 仍然通过首波交火、爆炸和返航。
