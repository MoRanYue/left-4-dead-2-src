# L4D2 SendTable 结构对照：2013 泄露源码 vs 2026 零售版

## 概览

| 指标 | 2013 自编译 server.dll | 2026 零售 server.dll |
|---|---|---|
| SendTable 数量 | 303 | 304 |
| 属性总数 | 1957 | 1960 |
| 仅 2026 有（新增表） | - | 1 |
| 仅 2013 有（消失表） | 0 | - |
| 同名表有属性变化 | 29 | 新增 3 / 删除 1 / 类型或位数变化 31 |

## 新增的表（2026 有、2013 无）

- `DT_ScriptBaseButton`（1 属性）

## 消失的表（2013 有、2026 无）


## 同名表的属性差异

| 表 | 2013 属性数 | 2026 属性数 | 新增 | 删除 | 类型/位数变化 |
|---|---|---|---|---|---|
| `DT_WeaponSpawn` | 13 | 14 | 1 | 0 | 0 |
| `DT_BasePlayer` | 33 | 34 | 1 | 0 | 0 |
| `DT_TerrorGameRules` | 48 | 49 | 1 | 0 | 0 |
| `DT_TESprite` | 5 | 5 | 0 | 0 | 1 |
| `DT_TESmoke` | 5 | 5 | 0 | 0 | 1 |
| `DT_TEPhysicsProp` | 13 | 13 | 0 | 0 | 1 |
| `DT_TELargeFunnel` | 3 | 3 | 0 | 0 | 1 |
| `DT_TEGlowSprite` | 6 | 6 | 0 | 0 | 1 |
| `DT_TEFizz` | 5 | 5 | 0 | 0 | 1 |
| `DT_TEExplosion` | 9 | 9 | 0 | 0 | 1 |
| `DT_TEClientProjectile` | 6 | 6 | 0 | 0 | 1 |
| `DT_TEBubbleTrail` | 7 | 7 | 0 | 0 | 1 |
| `DT_TEBubbles` | 7 | 7 | 0 | 0 | 1 |
| `DT_TEBreakModel` | 12 | 12 | 0 | 0 | 1 |
| `DT_TEBloodSprite` | 9 | 9 | 0 | 0 | 2 |
| `DT_Plasma` | 7 | 7 | 0 | 0 | 3 |
| `DT_LocalPlayerExclusive` | 20 | 19 | 0 | 1 | 0 |
| `DT_FuncAreaPortalWindow` | 5 | 5 | 0 | 0 | 1 |
| `DT_Func_Dust` | 12 | 12 | 0 | 0 | 1 |
| `DT_FireSmoke` | 7 | 7 | 0 | 0 | 2 |
| `DT_CSRagdoll` | 16 | 16 | 0 | 0 | 1 |
| `DT_CFish` | 8 | 8 | 0 | 0 | 1 |
| `DT_BoneFollower` | 3 | 3 | 0 | 0 | 1 |
| `DT_Beam` | 23 | 23 | 0 | 0 | 1 |
| `DT_BaseViewModel` | 16 | 16 | 0 | 0 | 1 |
| `DT_BaseEntity` | 40 | 40 | 0 | 0 | 1 |
| `DT_BaseCombatWeapon` | 15 | 15 | 0 | 0 | 2 |
| `DT_TESpriteSpray` | 7 | 7 | 0 | 0 | 1 |
| `DT_BaseBeam` | 15 | 15 | 0 | 0 | 2 |

## 明细（新增/删除/类型变化）

### `DT_BaseBeam`
类型/位数变化: m_nModelIndex, m_nHaloIndex

### `DT_BaseCombatWeapon`
类型/位数变化: m_iWorldModelIndex, m_iViewModelIndex

### `DT_BaseEntity`
类型/位数变化: m_nModelIndex

### `DT_BasePlayer`
新增: m_hLastWeapon

### `DT_BaseViewModel`
类型/位数变化: m_nModelIndex

### `DT_Beam`
类型/位数变化: m_nModelIndex

### `DT_BoneFollower`
类型/位数变化: m_modelIndex

### `DT_CFish`
类型/位数变化: m_nModelIndex

### `DT_CSRagdoll`
类型/位数变化: m_nModelIndex

### `DT_FireSmoke`
类型/位数变化: m_nFlameFromAboveModelIndex, m_nFlameModelIndex

### `DT_Func_Dust`
类型/位数变化: m_nModelIndex

### `DT_FuncAreaPortalWindow`
类型/位数变化: m_iBackgroundModelIndex

### `DT_LocalPlayerExclusive`
删除: m_hLastWeapon

### `DT_Plasma`
类型/位数变化: m_nGlowModelIndex, m_nPlasmaModelIndex, m_nPlasmaModelIndex2

### `DT_TEBloodSprite`
类型/位数变化: m_nSprayModel, m_nDropModel

### `DT_TEBreakModel`
类型/位数变化: m_nModelIndex

### `DT_TEBubbles`
类型/位数变化: m_nModelIndex

### `DT_TEBubbleTrail`
类型/位数变化: m_nModelIndex

### `DT_TEClientProjectile`
类型/位数变化: m_nModelIndex

### `DT_TEExplosion`
类型/位数变化: m_nModelIndex

### `DT_TEFizz`
类型/位数变化: m_nModelIndex

### `DT_TEGlowSprite`
类型/位数变化: m_nModelIndex

### `DT_TELargeFunnel`
类型/位数变化: m_nModelIndex

### `DT_TEPhysicsProp`
类型/位数变化: m_nModelIndex

### `DT_TerrorGameRules`
新增: m_bWaterSlowdownEnabled

### `DT_TESmoke`
类型/位数变化: m_nModelIndex

### `DT_TESprite`
类型/位数变化: m_nModelIndex

### `DT_TESpriteSpray`
类型/位数变化: m_nModelIndex

### `DT_WeaponSpawn`
新增: m_flGlowRange

## 说明

- 两份 JSON 均由运行时 dumper（build/ghidra/dump_sendtables.cpp）从进程内 server.dll 的 SendTable/SendProp 结构直接读出，含 name/type/bits/flags/elements/offset/low/high/nested/proxy。
- 线上（SendTable_WriteInfos）不传输 offset/proxy，客户端按名字匹配自己的 RecvTable；因此本表用于逆向分析/类表重建，不能直接喂给 2013 客户端联机。
- 2026 表多出的属性即 2013 客户端缺失 RecvProp 的部分（联机会报 "Missing RecvProp for ..."）。
