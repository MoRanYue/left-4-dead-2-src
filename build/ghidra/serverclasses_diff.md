# ServerClass 清单对比（2013 自编译 vs 2026 零售）

- 2013：`serverclasses_2013.json`，277 类，id 0..276，`Boomer` … `Witch`
- 2026：`serverclasses_2026.json`，278 类，id 0..277，`Boomer` … `Witch`
- 工具：`scdump.cpp`（运行时读 `server.dll` 里的 ServerClass 链表）

## 结论

2026 的清单 = 2013 的清单在 id 159 处插入 `CScriptBaseButton`，其余条目相对顺序完全一致
（2013 的 id>=159 在 2026 中整体 +1）。

验证：对 2013 的每一项 i，`2013[i].name == 2026[i].name (i<159)` 或
`2013[i].name == 2026[i+1].name (i>=159)` 全部成立。

## 影响

- 客户端已加 `C_ScriptBaseButton`（`DT_ScriptBaseButton`），服务端还缺同名 `CScriptBaseButton`；
- 类 id 对齐后，属性级差异（位宽/新增属性/属性顺序）仍需逐表同步，CRC 才能一致。
