# P3 ParityMatrix 覆盖验收（2026-12-04）

本页保存 `parity-check.mjs` 对 ParityMatrix 的自动检查结果。

## 命令

```powershell
node Tools/Migration/parity-check.mjs
```

## 结果

| 项 | 值 |
|---|---:|
| 数据行 | 22 |
| `UEStatus` 已填写 | 22/22（100.0%） |
| P3 行 | 9（B04/S01/R01/R02/W01/W02/X01/T01/A01） |
| P3 行含 UE 验收证据 | 9/9 |
| 空状态 / 字段数错误 / 缺失 P3 行 | 0 / 0 / 0 |
| 结论 | `passed=true` |

原始报告见 [parity.json](parity.json)。

## 口径

- 覆盖率定义为：每行都有非空 `UEStatus`，字段数为 9；P3 行还必须含“已实现/通过/已接/覆盖/已测”之一。AGENTS.md 要求玩法任务交付前更新对应行的 `UEStatus`，本检查把这条变成 CI 门禁。
- 这证明 **22/22 行都有 UE 侧状态与 P3 证据**；**不**证明每一行都已做 Unity 运行时数值对照。B04/S01/U01/U02 等行仍明确标注“Unity 运行时对照待采样/待做”，属于证据强度限制，不是 UE 功能缺失。
- 检查器不修改矩阵；只校验并输出 `Saved/BTBMigration/parity.json`。

## CI

`ue-ci.yml` 在 build/test 后用 `node Tools/Migration/parity-check.mjs` 校验；缺失或空状态会使 PR 失败。
