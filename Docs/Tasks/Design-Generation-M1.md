# BuiltToBreak · Vehicle Design M1

仅支持 Vehicle / Medium，`Seed` 为有符号 32 位整数，`TurretCount` 为 0–4。生成器从当前 Part Catalog 取值，输出普通 v1 Design；失败返回非零，不发布半成品或覆盖已有文件。不含 Light、Heavy、工坊或 PIE 试飞验收。

## macOS

使用 UE 5.9.0 / CL 61469031 构建 `BuiltToBreakEditor Mac Development` 后，在项目根目录运行；`-Output` 必须是尚未存在的文件：

```sh
ENGINE='/Users/Shared/Epic Games/UE_5.9/Engine'
"$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$PWD/BuiltToBreak.uproject" \
  -run=BTBGenerateDesign -Kind=Vehicle -Class=Medium -Seed=42 -TurretCount=2 \
  -Name=GeneratedMedium -Output=Saved/DesignGeneration/GeneratedMedium.design.json \
  -UserDir="$PWD/Saved/Automation/DesignGenerationCLI" \
  -DisablePlugins=AndroidFileServer -unattended -NullRHI -nosplash -nosound
```

读取 `BTB_DESIGN_GENERATION_REPORT ` 后的单行 JSON。相对输出路径基于项目根目录。目录指纹按稳定 ID 排序并保留部件内连接点顺序；它用于复现核对，不是安全签名。

## 验证

- `BTB.DesignGeneration.Vehicle.Medium`：人工放置重放、拓扑、满载供电、v1 存读、同名保护，以及重排、变更质量、替换标识和缺少能力的目录快照。
- 定向回归：`BTB.Build.Grid`、`BTB.Design.Store`、`BTB.Power.Network`。
- Mac 实测 `Seed=42 / TurretCount=2`：11 部件、2 炮塔、1 个连通分量、27 kg、供电 700/700。两个独立进程输出的 Design 和报告均逐字节相同；同名与非法参数返回非零。
- 未验收 Win64/DX12、完整自动化、打包、PIE 或正式工坊。
