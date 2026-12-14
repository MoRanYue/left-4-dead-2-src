# 2026 零售版网络协议差异与客户端补丁记录

本文记录用 `dump_sendtables.exe` 从 2013 自编译服与 2026 零售 listen 服提取 SendTable 后做的差异分析、按差异给 2013 客户端打的补丁，以及实测连零售服时撞到的服务端校验。

## 1. 差异总览（2013 → 2026）

- 表：303 → 304；属性：1957 → 1960。
- 新增表：`DT_ScriptBaseButton`（唯一属性 `baseclass`，type=6）。
- 新增属性 3 个：`DT_BasePlayer.m_hLastWeapon`、`DT_TerrorGameRules.m_bWaterSlowdownEnabled`、`DT_WeaponSpawn.m_flGlowRange`。
- 移除 1 个：`DT_LocalPlayerExclusive.m_hLastWeapon`（搬家到 `DT_BasePlayer`）。
- 31 处位数变化：模型索引 11 位 → 12 位（`SP_MODEL_INDEX_BITS`），2026 把模型索引上限从 2048 提到 4096。

机器可读结果：`sendtables_diff.json`；逐表报告：`SENDTABLES_DIFF.md`；补丁建议：`sendtables_client_patch_suggest.md`。生成器：`gen_sendtables_diff.ps1`。

## 2. 已应用到 2013 客户端的补丁

| 文件 | 修改 |
| --- | --- |
| `game/client/c_baseplayer.cpp` | `m_hLastWeapon` 从 `DT_LocalPlayerExclusive` 移到 `DT_BasePlayer` |
| `game/shared/terror/terrorgamerules.cpp` | 客户端 `RecvPropBool(m_bWaterSlowdownEnabled)`；服务端对称 `SendPropBool` |
| `game/shared/terror/terrorgamerules.h` | 新增 `CNetworkVar( bool, m_bWaterSlowdownEnabled )` |
| `game/client/terror/clientitemweaponspawn.cpp` | 新增 `RecvPropFloat(m_flGlowRange)` |
| `game/client/terror/clientitemweaponspawn.h` | 新增 `CNetworkVar( float, m_flGlowRange )` |
| `public/const.h` | `SP_MODEL_INDEX_BITS` 11 → 12 |

用 `build/build_client_vs2026.ps1` 重编译，`client.dll` 7,273,472 字节，构建通过。

## 3. 实测：连 2026 零售 listen 服

零售服：`left4dead2.exe -game left4dead2 -console -condebug -novid -windowed +map c1m1_hotel +sv_lan 1`。

2013 客户端：`sandbox\left4dead2.exe ... -multirun +connect 172.17.0.1:27015`。

结果：

```
Connected to 172.17.0.1:27015
Disconnect: Server uses different class tables.
```

服务端日志：

```
Client "(1)墨染月𝑴𝑹𝒀" connected (172.17.0.1:27006).
Dropped (1)墨染月𝑴𝑹𝒀 from server (Server uses different class tables)
```

注意：用 `127.0.0.1` 连不上是本地套接字绑定在 172.17.0.1 导致的（一直 `Retrying public(127.0.0.1:27015)`），换成本机适配器地址即可。

## 4. 机制

`engine/sv_client.cpp:1002-1038` `CGameClient::SendSignonData`：

```cpp
if ( SendTable_GetCRC() != (CRC32_t)0 )
    bClientHasdifferentTables = m_nSendtableCRC != SendTable_GetCRC();

if ( bClientHasdifferentTables ) {
    if ( sv_sendtables.GetBool() ) { ...发送完整表... }
    else { Disconnect( "Server uses different class tables" ); return false; }
}
```

零售服 `sv_sendtables` 默认 0 且是 `FCVAR_DEVELOPMENTONLY`（`engine/sv_client.cpp:47`，公开服被 `cmd.cpp:1200` 拦截），所以只要客户端的 class table CRC 与服务器不一致就被踢。

只补 3 个属性和位数不足以让 CRC 相等：CRC 由客户端编译进去的整套网络表决定，2026 多了 `DT_ScriptBaseButton`、类表内容/顺序/位数都变过，我们的 2013 客户端算出来的 CRC 必然不同。

## 5. 下一步（可选）

1. **运行时按 dump 重建 2026 表**：用 `sendtables_2026.json` 在客户端启动时构造 RecvTable（名字/类型/位数/嵌套），让 `SendTable_GetCRC()` 与服务器一致；未知属性用默认 proxy。工作量大，但能绕开 CRC 门槛。
2. **只对开发服**：自己的 listen 服开 `sv_sendtables 1`（我们编译的服务端可以改掉 `FCVAR_DEVELOPMENTONLY` 或直接 `sv_sendtables 1`），零售客户端连我们——反向兼容。
3. 签名/VAC/GC 仍是后续门槛（见 `VS2026_BUILD.md` 与零售服兼容性评估）。

## 6. 工具

- `dump_sendtables.exe <pid> <module-substring> <out.json>`：运行时扫描 SendTable，输出 JSON。
- `gen_sendtables_diff.ps1 -OldJson ... -NewJson ... -OutDir ...`：生成上述三份报告。
