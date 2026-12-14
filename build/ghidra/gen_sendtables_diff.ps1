<#
.SYNOPSIS
    对比两份 sendtables_*.json（运行时 dump 的 Source 引擎 SendTable 结构），
    自动生成差异报告、机器可读 diff 和客户端 RecvTable 补丁建议。

.DESCRIPTION
    - 输入：两个 JSON（旧版 / 新版），由 dump_sendtables.exe 生成。
    - 输出（默认写到脚本所在目录）：
        SENDTABLES_DIFF.md            人类可读对照报告
        sendtables_diff.json          机器可读差异（供后续工具消费）
        sendtables_client_patch_suggest.md  按 dump 类型生成的 C++ 补丁建议
    - 说明：线上协议（SendTable_WriteInfos）不传输 offset/proxy，
      客户端按名字匹配自己的 RecvTable；因此补丁建议只覆盖“名字/类型/位数”，
      offset 由客户端本地类成员决定。

.PARAMETER OldJson
    旧版 dump，例如 build/ghidra/sendtables_2013.json

.PARAMETER NewJson
    新版 dump，例如 build/ghidra/sendtables_2026.json

.PARAMETER OutDir
    输出目录，默认脚本所在目录

.PARAMETER RepoRoot
    源码根目录（用于定位 RecvTable 定义位置），默认脚本目录的上两级
#>
param(
    [Parameter(Mandatory = $true)][string]$OldJson,
    [Parameter(Mandatory = $true)][string]$NewJson,
    [string]$OutDir = $PSScriptRoot,
    [string]$RepoRoot = (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent)
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Path $OutDir -Force | Out-Null }
$OutDir = (Resolve-Path $OutDir).Path
$OldJson = (Resolve-Path $OldJson).Path
$NewJson = (Resolve-Path $NewJson).Path

function Get-PropCtor([object]$p) {
    # DPT 类型：0=Int 1=Float 2=Vector 3=VectorXY 4=String 5=Array 6=DataTable 7=Int64
    switch ([int]$p.type) {
        0 {
            if ([int]$p.bits -eq 1) { return 'RecvPropBool' }
            if (($p.name -like 'm_h*') -and ([int]$p.bits -ge 21)) { return 'RecvPropEHandle' }
            return 'RecvPropInt'
        }
        1 { return 'RecvPropFloat' }
        2 { return 'RecvPropVector' }
        3 { return 'RecvPropVectorXY' }
        4 { return 'RecvPropString' }
        7 { return 'RecvPropInt64' }
        default { return $null }
    }
}

function Format-PropSnippet([object]$p, [string]$indent = "`t`t") {
    $ctor = Get-PropCtor $p
    if (-not $ctor) { return $null }
    $comment = "// 2026: type=$($p.type) bits=$($p.bits) flags=0x{0:X}" -f [int]$p.flags
    if ($ctor -eq 'RecvPropInt' -and [int]$p.bits -gt 1) {
        return "$indent$ctor`t( RECVINFO( $($p.name) ), 0, sizeof(int), $($p.bits) ),`t$comment"
    }
    return "$indent$ctor`t( RECVINFO( $($p.name) ) ),`t$comment"
}

$old = Get-Content $OldJson -Raw | ConvertFrom-Json
$new = Get-Content $NewJson -Raw | ConvertFrom-Json
$oldTables = @{}; foreach ($t in $old.tables) { $oldTables[$t.name] = $t }
$newTables = @{}; foreach ($t in $new.tables) { $newTables[$t.name] = $t }

$addedTables = @($newTables.Keys | Where-Object { -not $oldTables.ContainsKey($_) } | Sort-Object)
$removedTables = @($oldTables.Keys | Where-Object { -not $newTables.ContainsKey($_) } | Sort-Object)

# 建立 DT 表名 -> 客户端 RecvTable 定义位置 的索引
$tableIndex = @{}
$recvRe = [regex]'BEGIN_RECV_TABLE(?:_NOBASE)?\s*\(\s*([A-Za-z0-9_]+)\s*,\s*(DT_[A-Za-z0-9_]+)\s*\)'
$clientRe = [regex]'IMPLEMENT_CLIENTCLASS_DT\s*\(\s*([A-Za-z0-9_]+)\s*,\s*(DT_[A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*\)'
$sharedRe = [regex]'BEGIN_NETWORK_TABLE(?:_NOBASE)?\s*\(\s*([A-Za-z0-9_]+)\s*,\s*(DT_[A-Za-z0-9_]+)\s*\)'
$scanRoots = @((Join-Path $RepoRoot 'game'), (Join-Path $RepoRoot 'engine'))
foreach ($root in $scanRoots) {
    if (-not (Test-Path $root)) { continue }
    foreach ($f in Get-ChildItem $root -Recurse -File -Include *.cpp, *.h -ErrorAction SilentlyContinue) {
        $lines = [System.IO.File]::ReadAllLines($f.FullName)
        for ($i = 0; $i -lt $lines.Length; $i++) {
            foreach ($re in @($recvRe, $clientRe, $sharedRe)) {
                $m = $re.Match($lines[$i])
                if ($m.Success) {
                    $dt = $m.Groups[2].Value
                    if (-not $tableIndex.ContainsKey($dt)) {
                        $kind = if ($re -eq $recvRe) { 'recv' } elseif ($re -eq $clientRe) { 'clientclass' } else { 'shared' }
                        $tableIndex[$dt] = [pscustomobject]@{ File = $f.FullName.Replace($RepoRoot + '\', ''); Line = $i + 1; Kind = $kind; Class = $m.Groups[1].Value }
                    }
                }
            }
        }
    }
}

# 逐表比较
$changed = @()
$totalAdd = 0; $totalDel = 0; $totalType = 0
foreach ($name in ($oldTables.Keys | Where-Object { $newTables.ContainsKey($_) } | Sort-Object)) {
    $pa = @{}; foreach ($p in $oldTables[$name].props) { $pa[$p.name] = $p }
    $pb = @{}; foreach ($p in $newTables[$name].props) { $pb[$p.name] = $p }
    $add = @($pb.Keys | Where-Object { -not $pa.ContainsKey($_) })
    $del = @($pa.Keys | Where-Object { -not $pb.ContainsKey($_) })
    $typeChg = @($pb.Keys | Where-Object {
            $pa.ContainsKey($_) -and (([int]$pa[$_].type -ne [int]$pb[$_].type) -or ([int]$pa[$_].bits -ne [int]$pb[$_].bits))
        })
    if ($add.Count -or $del.Count -or $typeChg.Count) {
        $totalAdd += $add.Count; $totalDel += $del.Count; $totalType += $typeChg.Count
        $changed += [pscustomobject]@{
            Table      = $name
            OldProps   = $pa.Count
            NewProps   = $pb.Count
            Added      = @($add | Sort-Object)
            Removed    = @($del | Sort-Object)
            TypeChange = @($typeChg | Sort-Object)
            Where      = $tableIndex[$name]
        }
    }
}

$sumOld = ($old.tables | ForEach-Object { $_.props.Count } | Measure-Object -Sum).Sum
$sumNew = ($new.tables | ForEach-Object { $_.props.Count } | Measure-Object -Sum).Sum

# ---------- 机器可读 diff ----------
$diffObj = [ordered]@{
    oldDump      = (Resolve-Path $OldJson).Path
    newDump      = (Resolve-Path $NewJson).Path
    oldTables    = $oldTables.Count
    newTables    = $newTables.Count
    oldProps     = $sumOld
    newProps     = $sumNew
    addedTables  = $addedTables
    removedTables = $removedTables
    changedTables = @($changed | ForEach-Object {
            [ordered]@{
                table      = $_.Table
                oldProps   = $_.OldProps
                newProps   = $_.NewProps
                added      = $_.Added
                removed    = $_.Removed
                typeChange = $_.TypeChange
                source     = if ($_.Where) { "$($_.Where.File):$($_.Where.Line) ($($_.Where.Kind))" } else { $null }
            }
        })
}
[System.IO.File]::WriteAllText((Join-Path $OutDir 'sendtables_diff.json'), ($diffObj | ConvertTo-Json -Depth 8), [System.Text.UTF8Encoding]::new($false))

# ---------- 人类可读报告 ----------
$sb = [System.Text.StringBuilder]::new()
[void]$sb.AppendLine('# L4D2 SendTable 结构对照报告（自动生成）')
[void]$sb.AppendLine('')
[void]$sb.AppendLine("- 旧版：``$OldJson``（$($oldTables.Count) 表 / $sumOld 属性）")
[void]$sb.AppendLine("- 新版：``$NewJson``（$($newTables.Count) 表 / $sumNew 属性）")
[void]$sb.AppendLine('')
[void]$sb.AppendLine('## 概览')
[void]$sb.AppendLine('')
[void]$sb.AppendLine('| 指标 | 旧版 | 新版 |')
[void]$sb.AppendLine('|---|---|---|')
[void]$sb.AppendLine("| SendTable 数量 | $($oldTables.Count) | $($newTables.Count) |")
[void]$sb.AppendLine("| 属性总数 | $sumOld | $sumNew |")
[void]$sb.AppendLine("| 仅新版有（新增表） | - | $($addedTables.Count) |")
[void]$sb.AppendLine("| 仅旧版有（消失表） | $($removedTables.Count) | - |")
[void]$sb.AppendLine("| 同名表属性变化 | $($changed.Count) 张（+$totalAdd / -$totalDel / 类型或位数 $totalType） | - |")
[void]$sb.AppendLine('')
[void]$sb.AppendLine('## 新增的表')
[void]$sb.AppendLine('')
if ($addedTables.Count -eq 0) { [void]$sb.AppendLine('（无）') }
foreach ($n in $addedTables) { [void]$sb.AppendLine("- ``$n``（$($newTables[$n].props.Count) 属性）") }
[void]$sb.AppendLine('')
[void]$sb.AppendLine('## 消失的表')
[void]$sb.AppendLine('')
if ($removedTables.Count -eq 0) { [void]$sb.AppendLine('（无）') }
foreach ($n in $removedTables) { [void]$sb.AppendLine("- ``$n``（$($oldTables[$n].props.Count) 属性）") }
[void]$sb.AppendLine('')
[void]$sb.AppendLine('## 同名表的属性差异')
[void]$sb.AppendLine('')
[void]$sb.AppendLine('| 表 | 旧属性数 | 新属性数 | 新增 | 删除 | 类型/位数 | 源码位置 |')
[void]$sb.AppendLine('|---|---|---|---|---|---|---|')
foreach ($c in ($changed | Sort-Object { $_.Added.Count } -Descending)) {
    $where = if ($c.Where) { "$($c.Where.File):$($c.Where.Line)" } else { '?' }
    [void]$sb.AppendLine("| ``$($c.Table)`` | $($c.OldProps) | $($c.NewProps) | $($c.Added.Count) | $($c.Removed.Count) | $($c.TypeChange.Count) | $where |")
}
[void]$sb.AppendLine('')
[void]$sb.AppendLine('## 明细')
foreach ($c in ($changed | Sort-Object Table)) {
    [void]$sb.AppendLine('')
    [void]$sb.AppendLine("### ``$($c.Table)``")
    if ($c.Added.Count) { [void]$sb.AppendLine("新增属性: $($c.Added -join ', ')") }
    if ($c.Removed.Count) { [void]$sb.AppendLine("删除属性: $($c.Removed -join ', ')") }
    if ($c.TypeChange.Count) { [void]$sb.AppendLine("类型/位数变化: $($c.TypeChange -join ', ')") }
}
[void]$sb.AppendLine('')
[void]$sb.AppendLine('## 说明')
[void]$sb.AppendLine('')
[void]$sb.AppendLine('- 数据来自运行时 dump（进程内 SendTable/SendProp 结构），含 name/type/bits/flags/elements/offset/low/high/nested/proxy。')
[void]$sb.AppendLine('- 线上（SendTable_WriteInfos）不传输 offset/proxy；客户端按名字匹配自己的 RecvTable，offset 由本地类成员决定。')
[void]$sb.AppendLine('- 新增属性/表 = 旧版客户端缺失的部分；模型索引位数变化会直接改变位流宽度。')
[System.IO.File]::WriteAllText((Join-Path $OutDir 'SENDTABLES_DIFF.md'), $sb.ToString(), [System.Text.UTF8Encoding]::new($false))

# ---------- 客户端补丁建议 ----------
$sb2 = [System.Text.StringBuilder]::new()
[void]$sb2.AppendLine('# 客户端 RecvTable 补丁建议（由 dump 自动生成）')
[void]$sb2.AppendLine('')
[void]$sb2.AppendLine('> 只覆盖名字/类型/位数；成员声明、类表（class table）等需要人工处理。')
[void]$sb2.AppendLine('')
[void]$sb2.AppendLine('## 1. 全局位数常量')
[void]$sb2.AppendLine('')
[void]$sb2.AppendLine('`public/const.h`：`SP_MODEL_INDEX_BITS 11` → `12`（dump 显示 2026 所有模型索引属性为 12 位）。')
[void]$sb2.AppendLine('')
[void]$sb2.AppendLine('## 2. 逐表补丁建议')
foreach ($c in ($changed | Sort-Object Table)) {
    if (-not ($c.Added.Count -or $c.Removed.Count -or $c.TypeChange.Count)) { continue }
    $where = if ($c.Where) { "$($c.Where.File):$($c.Where.Line)" } else { '（未定位）' }
    [void]$sb2.AppendLine('')
    [void]$sb2.AppendLine("### ``$($c.Table)`` — $where")
    foreach ($n in $c.Added) {
        $p = $newTables[$c.Table].props | Where-Object { $_.name -eq $n }
        $snip = Format-PropSnippet $p
        if ($snip) { [void]$sb2.AppendLine('```cpp'); [void]$sb2.AppendLine($snip); [void]$sb2.AppendLine('```') } else { [void]$sb2.AppendLine("- ``$n``：类型 $($p.type)/$($p.bits) 位，需手工处理（数组/嵌套/字符串等）") }
    }
    foreach ($n in $c.Removed) {
        [void]$sb2.AppendLine("- 删除 ``$n`` 的 RecvProp（新版已移除）")
    }
    foreach ($n in $c.TypeChange) {
        $pa = $oldTables[$c.Table].props | Where-Object { $_.name -eq $n }
        $pb = $newTables[$c.Table].props | Where-Object { $_.name -eq $n }
        [void]$sb2.AppendLine("- ``$n``：位数/类型 $($pa.type)/$($pa.bits) → $($pb.type)/$($pb.bits)")
    }
}
[void]$sb2.AppendLine('')
[void]$sb2.AppendLine('## 3. 需要人工处理的项')
[void]$sb2.AppendLine('')
[void]$sb2.AppendLine('- 新增表（如 `DT_ScriptBaseButton`）需要新增对应的客户端网络类 + RecvTable；否则服务端发送该类时会因缺类失败。')
[void]$sb2.AppendLine('- 新增属性需要对应客户端类成员（或临时占位成员）才能编译通过。')
[void]$sb2.AppendLine('- 服务端 class table CRC 与 2026 零售服不一定一致，联机仍受 `sv_sendtables`/VAC/GC 等限制。')
[System.IO.File]::WriteAllText((Join-Path $OutDir 'sendtables_client_patch_suggest.md'), $sb2.ToString(), [System.Text.UTF8Encoding]::new($false))

"tables: $($oldTables.Count) -> $($newTables.Count); props: $sumOld -> $sumNew"
"addedTables: $($addedTables -join ', ')"
"removedTables: $($removedTables -join ', ')"
"changedTables: $($changed.Count); +$totalAdd props, -$totalDel props, $totalType type/bits changes"
"outputs: SENDTABLES_DIFF.md, sendtables_diff.json, sendtables_client_patch_suggest.md -> $OutDir"
