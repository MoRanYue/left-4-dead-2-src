# L4D2 SendTable 结构对照报告（自动生成）

- 旧版：`D:\GITHUB\left-4-dead-2\build\ghidra\sendtables_2013.json`（303 表 / 1957 属性）
- 新版：`D:\GITHUB\left-4-dead-2\build\ghidra\sendtables_2026.json`（304 表 / 1960 属性）

## 概览

| 指标 | 旧版 | 新版 |
|---|---|---|
| SendTable 数量 | 303 | 304 |
| 属性总数 | 1957 | 1960 |
| 仅新版有（新增表） | - | 1 |
| 仅旧版有（消失表） | 0 | - |
| 同名表属性变化 | 29 张（+3 / -1 / 类型或位数 31） | - |

## 新增的表

- `DT_ScriptBaseButton`（1 属性）

## 消失的表

（无）

## 同名表的属性差异

| 表 | 旧属性数 | 新属性数 | 新增 | 删除 | 类型/位数 | 源码位置 |
|---|---|---|---|---|---|---|
| `DT_WeaponSpawn` | 13 | 14 | 1 | 0 | 0 | game\client\terror\clientitemweaponspawn.cpp:89 |
| `DT_BasePlayer` | 33 | 34 | 1 | 0 | 0 | game\client\c_baseplayer.cpp:239 |
| `DT_TerrorGameRules` | 48 | 49 | 1 | 0 | 0 | game\shared\terror\terrorgamerules.cpp:124 |
| `DT_TESprite` | 5 | 5 | 0 | 0 | 1 | ? |
| `DT_TESmoke` | 5 | 5 | 0 | 0 | 1 | ? |
| `DT_TEPhysicsProp` | 13 | 13 | 0 | 0 | 1 | ? |
| `DT_TELargeFunnel` | 3 | 3 | 0 | 0 | 1 | ? |
| `DT_TEGlowSprite` | 6 | 6 | 0 | 0 | 1 | ? |
| `DT_TEFizz` | 5 | 5 | 0 | 0 | 1 | ? |
| `DT_TEExplosion` | 9 | 9 | 0 | 0 | 1 | ? |
| `DT_TEClientProjectile` | 6 | 6 | 0 | 0 | 1 | ? |
| `DT_TEBubbleTrail` | 7 | 7 | 0 | 0 | 1 | ? |
| `DT_TEBubbles` | 7 | 7 | 0 | 0 | 1 | ? |
| `DT_TEBreakModel` | 12 | 12 | 0 | 0 | 1 | ? |
| `DT_TEBloodSprite` | 9 | 9 | 0 | 0 | 2 | game\client\c_te_bloodsprite.cpp:54 |
| `DT_Plasma` | 7 | 7 | 0 | 0 | 3 | game\client\c_plasma.cpp:160 |
| `DT_LocalPlayerExclusive` | 20 | 19 | 0 | 1 | 0 | game\client\c_baseplayer.cpp:198 |
| `DT_FuncAreaPortalWindow` | 5 | 5 | 0 | 0 | 1 | game\client\c_func_areaportalwindow.cpp:48 |
| `DT_Func_Dust` | 12 | 12 | 0 | 0 | 1 | ? |
| `DT_FireSmoke` | 7 | 7 | 0 | 0 | 2 | game\client\c_fire_smoke.cpp:83 |
| `DT_CSRagdoll` | 16 | 16 | 0 | 0 | 1 | ? |
| `DT_CFish` | 8 | 8 | 0 | 0 | 1 | ? |
| `DT_BoneFollower` | 3 | 3 | 0 | 0 | 1 | game\client\c_baseanimating.cpp:6719 |
| `DT_Beam` | 23 | 23 | 0 | 0 | 1 | game\shared\beam_shared.cpp:192 |
| `DT_BaseViewModel` | 16 | 16 | 0 | 0 | 1 | game\shared\baseviewmodel_shared.cpp:637 |
| `DT_BaseEntity` | 40 | 40 | 0 | 0 | 1 | game\client\c_baseentity.cpp:522 |
| `DT_BaseCombatWeapon` | 15 | 15 | 0 | 0 | 2 | game\shared\basecombatweapon_shared.cpp:2934 |
| `DT_TESpriteSpray` | 7 | 7 | 0 | 0 | 1 | ? |
| `DT_BaseBeam` | 15 | 15 | 0 | 0 | 2 | game\client\c_te_basebeam.cpp:65 |

## 明细

### `DT_BaseBeam`
类型/位数变化: m_nHaloIndex, m_nModelIndex

### `DT_BaseCombatWeapon`
类型/位数变化: m_iViewModelIndex, m_iWorldModelIndex

### `DT_BaseEntity`
类型/位数变化: m_nModelIndex

### `DT_BasePlayer`
新增属性: m_hLastWeapon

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
删除属性: m_hLastWeapon

### `DT_Plasma`
类型/位数变化: m_nGlowModelIndex, m_nPlasmaModelIndex, m_nPlasmaModelIndex2

### `DT_TEBloodSprite`
类型/位数变化: m_nDropModel, m_nSprayModel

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
新增属性: m_bWaterSlowdownEnabled

### `DT_TESmoke`
类型/位数变化: m_nModelIndex

### `DT_TESprite`
类型/位数变化: m_nModelIndex

### `DT_TESpriteSpray`
类型/位数变化: m_nModelIndex

### `DT_WeaponSpawn`
新增属性: m_flGlowRange

## 说明

- 数据来自运行时 dump（进程内 SendTable/SendProp 结构），含 name/type/bits/flags/elements/offset/low/high/nested/proxy。
- 线上（SendTable_WriteInfos）不传输 offset/proxy；客户端按名字匹配自己的 RecvTable，offset 由本地类成员决定。
- 新增属性/表 = 旧版客户端缺失的部分；模型索引位数变化会直接改变位流宽度。
