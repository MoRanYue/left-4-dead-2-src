# 零售 server.dll 的 FID 标注结果

## 结论

用自编译 `server.dll`（带 `server.pdb`）建 Function ID 库，再对 2026 零售 `server.dll` 跑 `Function ID` 分析：

| 指标 | 数值 |
| --- | --- |
| 零售 server.dll 函数总数（分析后） | 22,985 |
| 被 FID 命名（非 `FUN_`） | **4,688（20.4%）** |
| 其中唯一函数名 | 1,980 个不同名字 |
| 名字只出现一次（较高可信） | 1,670 |
| 名字被 ≥2 个函数共用 | 3,018 |
| 名字被 ≥5 个函数共用（大概率误配） | 2,473 |
| 名字冲突加 `FID_conflict:` 前缀 | 260 |

高置信度（唯一名）约 **1,670 个函数（7.3%）**；其余多为短小函数/内联副本的重复命中，
例如 `Grow` 命中 323 次、`~CUtlVector<CDragDropHelperPanel::DragHelperPanel_t,...>` 命中 142 次、
`InitVar` 105 次——这些是 FID 对"指令序列极短且通用"的函数过度匹配的典型表现。

## 产物

- FID 库：`D:\GITHUB\left-4-dead-2\build\ghidra\l4d2_selfbuilt.fidb`
  （库名 `L4D2:2026:selfbuilt`，入库 26,463 条；源程序 39,951 个函数中 13,488 个被排除：
  8,437 个哈希过短、5,006 个重复、44 个无符号、1 个 thunk）
- 源程序（自编译 server.dll + PDB）：`build\ghidra\proj\L4D2Fid` 项目里的 `/server.dll`
- 已标注的零售程序：同项目里的 `/retail_server.dll`（来自
  `E:\SteamLibrary\steamapps\common\Left 4 Dead 2\left4dead2\bin\server.dll`，9,130,800 字节）
- 脚本：`build\ghidra\scripts\CreateFid.java`、`ApplyFid.java`、`ReportFid.java`、`ReportFid2.java`、`RefineReport.java`

## 复现/在现有 Ghidra 会话里使用

1. `Tools → Function ID → Attach Function ID Database…` 选上面的 `.fidb`
2. 对零售 `server.dll` 跑一次 `Analysis → Auto Analyze`（Function ID 勾选）
3. 想提高精度：把 `Function ID.Instruction Count Threshold` 从 14.6 调高（如 25–30），
   可显著减少 `Grow`/`InitVar` 这类短函数误配，代价是覆盖率下降

## 限制

- FID 只给函数命名，不迁移全局变量、vtable、结构体/枚举类型
- 我们是 VS2026(v145) 编的 2013 快照，零售是 2026 构建，编译器/优化/代码更新都会降低命中率
- 数据/类型请用 Version Tracking（source=自编译 server.dll，dest=零售 server.dll）后
  `Apply Data Types`
- 若 Valve 符号服务器能拿到 2026 官方 `server.pdb`，PDB Universal 直接加载比 FID 精确得多
