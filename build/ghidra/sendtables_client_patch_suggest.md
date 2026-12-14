# 客户端 RecvTable 补丁建议（由 dump 自动生成）

> 只覆盖名字/类型/位数；成员声明、类表（class table）等需要人工处理。

## 1. 全局位数常量

`public/const.h`：`SP_MODEL_INDEX_BITS 11` → `12`（dump 显示 2026 所有模型索引属性为 12 位）。

## 2. 逐表补丁建议

### `DT_BaseBeam` — game\client\c_te_basebeam.cpp:65
- `m_nHaloIndex`：位数/类型 0/11 → 0/12
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_BaseCombatWeapon` — game\shared\basecombatweapon_shared.cpp:2934
- `m_iViewModelIndex`：位数/类型 0/11 → 0/12
- `m_iWorldModelIndex`：位数/类型 0/11 → 0/12

### `DT_BaseEntity` — game\client\c_baseentity.cpp:522
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_BasePlayer` — game\client\c_baseplayer.cpp:239
```cpp
		RecvPropEHandle	( RECVINFO( m_hLastWeapon ) ),	// 2026: type=0 bits=21 flags=0x100005
```

### `DT_BaseViewModel` — game\shared\baseviewmodel_shared.cpp:637
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_Beam` — game\shared\beam_shared.cpp:192
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_BoneFollower` — game\client\c_baseanimating.cpp:6719
- `m_modelIndex`：位数/类型 0/11 → 0/12

### `DT_CFish` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_CSRagdoll` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_FireSmoke` — game\client\c_fire_smoke.cpp:83
- `m_nFlameFromAboveModelIndex`：位数/类型 0/11 → 0/12
- `m_nFlameModelIndex`：位数/类型 0/11 → 0/12

### `DT_Func_Dust` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_FuncAreaPortalWindow` — game\client\c_func_areaportalwindow.cpp:48
- `m_iBackgroundModelIndex`：位数/类型 0/11 → 0/12

### `DT_LocalPlayerExclusive` — game\client\c_baseplayer.cpp:198
- 删除 `m_hLastWeapon` 的 RecvProp（新版已移除）

### `DT_Plasma` — game\client\c_plasma.cpp:160
- `m_nGlowModelIndex`：位数/类型 0/11 → 0/12
- `m_nPlasmaModelIndex`：位数/类型 0/11 → 0/12
- `m_nPlasmaModelIndex2`：位数/类型 0/11 → 0/12

### `DT_TEBloodSprite` — game\client\c_te_bloodsprite.cpp:54
- `m_nDropModel`：位数/类型 0/11 → 0/12
- `m_nSprayModel`：位数/类型 0/11 → 0/12

### `DT_TEBreakModel` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TEBubbles` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TEBubbleTrail` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TEClientProjectile` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TEExplosion` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TEFizz` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TEGlowSprite` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TELargeFunnel` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TEPhysicsProp` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TerrorGameRules` — game\shared\terror\terrorgamerules.cpp:124
```cpp
		RecvPropBool	( RECVINFO( m_bWaterSlowdownEnabled ) ),	// 2026: type=0 bits=1 flags=0x1
```

### `DT_TESmoke` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TESprite` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_TESpriteSpray` — （未定位）
- `m_nModelIndex`：位数/类型 0/11 → 0/12

### `DT_WeaponSpawn` — game\client\terror\clientitemweaponspawn.cpp:89
```cpp
		RecvPropFloat	( RECVINFO( m_flGlowRange ) ),	// 2026: type=1 bits=0 flags=0x4
```

## 3. 需要人工处理的项

- 新增表（如 `DT_ScriptBaseButton`）需要新增对应的客户端网络类 + RecvTable；否则服务端发送该类时会因缺类失败。
- 新增属性需要对应客户端类成员（或临时占位成员）才能编译通过。
- 服务端 class table CRC 与 2026 零售服不一定一致，联机仍受 `sv_sendtables`/VAC/GC 等限制。
