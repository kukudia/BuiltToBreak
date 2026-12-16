# BuiltToBreak · Vehicle 工坊生成 M3

在正式 BuildWorkshop 的 **Design / Enemy** 页签打开「生成载具」，填写新 Design 名称、种子、炮塔数和 Light / Medium / Heavy 档位。生成后会保存到当前页签对应的库并打开，可继续编辑、保存和重新打开。Building / Base 不提供入口。

工坊与 CLI 共用 M2 生成器。Widget 只提交表单意图；控制器负责校验和回显；工坊先准备候选编辑会话，库使用 v1 的原子、只创建发布。重名、无效参数、生成无解或写入失败不会覆盖原文件或切换当前 Design。名称焦点期间不响应工坊快捷键。生成控件、动作反馈和错误均来自既有中英文 DataTable。

## 验收

- 在隔离 UserDir 的 Mac Metal PIE 游戏窗口验证 1280×720 布局。英、中文控件都位于左库面板内，不侵入构型区；输入焦点测试模拟数字和旋转按键，确认没有触发编辑。
- `BTB.Editor.WorkshopGeneration` 测两种目标、生成后编辑与重开、撞名、无效输入、文件发布失败时保留原文件和视角，以及 Building / Base 禁用。
- 定向回归包括 `BTB.Editor.LocalizationTable`、`BTB.Build.Workshop`、`BTB.Build.WorkshopUnitySave` 和 `BTB.Editor.OutpostExamples`。新增 14 条中英文记录，原 368 条逐条保留。
- Unreal 自动导出在此 Mac PIE 模式下不能稳定选择独立游戏窗口；验收用实际游戏视口与控件边界，不把编辑器截图当成游戏窗口证据。未执行 Win64/DX12 完整验证及打包。较宽的 Mac NullRHI 探查中 `BTB.Sim.Vehicle` 和 `BTB.Sim.TurretFire` 有失败，不列为已通过的回归。
