# 场景机库迁移验收

Unity 固定基线 a07efb53，时序条目 40bab6a7。正式攻城部署和战间阶段可点击场景泊位标记。标记投影在随泊位移动的世界锚点上，遇到命令面板时移到旁边并画出引线。泊位外壳和已停靠舰船的可见性射线也接入同一预览入口。

UE 5.9 Preview 2（CL 60738873）Win64 Development Editor 构建成功。DX12 PIE 从 L_FinchPreview 的正式菜单选择 Meridian 与 Finch，按视口坐标点击实际 HUD 命中框，验证泊位选择、镜头切换、取消不扣币和确认后部署扣费。日志位于 Saved/Logs/SiegeSceneHangar-DX12-5.log。在预览后向泊位放入阻挡件，验证确认被拒、继续保留预览且未扣币或加入舰队。移除阻挡件后再次确认，部署与扣费成功。机库实体射线、交换时忽略旧舰、自动部署跳过阻挡泊位和 Unity 人工画面对照待验。

~~~powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' "$PWD/BuiltToBreak.uproject" -dx12 -unattended -nosplash -nosound '-ExecCmds=Automation RunTests BTB.Editor.SiegeSceneHangar' '-TestExit=Automation Test Queue Empty' "-abslog=$PWD/Saved/Logs/SiegeSceneHangar-DX12-5.log"
~~~
