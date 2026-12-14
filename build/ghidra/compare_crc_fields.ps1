# Compare two sendtable dumps on every field that SendTable_ComputeCRC hashes:
# table name, nProps, per prop: type, name, flags, nested name / exclude name /
# elements / (low, high, bits).
# Usage: pwsh -File compare_crc_fields.ps1 [-Old <json>] [-New <json>] [-ShowOk]
param(
    [string]$Old = 'D:\GITHUB\left-4-dead-2\build\ghidra\sendtables_2013.json',
    [string]$New = 'D:\GITHUB\left-4-dead-2\build\ghidra\sendtables_2026.json',
    [switch]$ShowOk
)

$oldDoc = Get-Content -LiteralPath $Old -Raw | ConvertFrom-Json
$newDoc = Get-Content -LiteralPath $New -Raw | ConvertFrom-Json

$oldT = @{}
foreach ($t in $oldDoc.tables) { $oldT[$t.name] = $t }
$newT = @{}
foreach ($t in $newDoc.tables) { $newT[$t.name] = $t }

function FmtNum($v) {
    $d = [double]$v
    if ([math]::Abs($d) -lt 1e-6) { return '0' }
    return $d.ToString('R', [System.Globalization.CultureInfo]::InvariantCulture)
}

$lines = New-Object System.Collections.Generic.List[string]
$tableDiffs = 0
$propDiffs = 0

foreach ($name in ($newT.Keys | Sort-Object)) {
    if (-not $oldT.ContainsKey($name)) {
        $lines.Add("TABLE-ONLY-NEW  $name")
        $tableDiffs++
        continue
    }
    $ot = $oldT[$name]; $nt = $newT[$name]
    $op = @{}; foreach ($p in $ot.props) { $op[$p.name] = $p }
    $np = @{}; foreach ($p in $nt.props) { $np[$p.name] = $p }

    if ($ot.props.Count -ne $nt.props.Count) {
        $lines.Add("TABLE-PROPCOUNT $name old=$($ot.props.Count) new=$($nt.props.Count)")
        $tableDiffs++
    }

    # new props
    foreach ($pn in ($np.Keys | Sort-Object)) {
        if (-not $op.ContainsKey($pn)) {
            $p = $np[$pn]
            $lines.Add("PROP-NEW        $name.$pn type=$($p.type) bits=$($p.bits) flags=0x$('{0:X}' -f [int]$p.flags) nested=$($p.nested)")
            $propDiffs++
        }
    }
    # removed props
    foreach ($pn in ($op.Keys | Sort-Object)) {
        if (-not $np.ContainsKey($pn)) {
            $p = $op[$pn]
            $lines.Add("PROP-GONE       $name.$pn type=$($p.type) bits=$($p.bits) flags=0x$('{0:X}' -f [int]$p.flags) nested=$($p.nested)")
            $propDiffs++
        }
    }
    # changed props
    foreach ($pn in ($np.Keys | Sort-Object)) {
        if (-not $op.ContainsKey($pn)) { continue }
        $a = $op[$pn]; $b = $np[$pn]
        $d = New-Object System.Collections.Generic.List[string]
        if ([int]$a.type -ne [int]$b.type) { $d.Add("type $($a.type)->$($b.type)") }
        if ([int]$a.bits -ne [int]$b.bits) { $d.Add("bits $($a.bits)->$($b.bits)") }
        if ([int]$a.flags -ne [int]$b.flags) { $d.Add("flags 0x$('{0:X}' -f [int]$a.flags)->0x$('{0:X}' -f [int]$b.flags)") }
        if ([int]$a.elements -ne [int]$b.elements) { $d.Add("elements $($a.elements)->$($b.elements)") }
        $an = if ($a.nested) { $a.nested } else { '' }
        $bn = if ($b.nested) { $b.nested } else { '' }
        if ($an -ne $bn) { $d.Add("nested '$an'->'$bn'") }
        if ((FmtNum $a.low) -ne (FmtNum $b.low)) { $d.Add("low $(FmtNum $a.low)->$(FmtNum $b.low)") }
        if ((FmtNum $a.high) -ne (FmtNum $b.high)) { $d.Add("high $(FmtNum $a.high)->$(FmtNum $b.high)") }
        if ($d.Count -gt 0) {
            $lines.Add("PROP-CHG        $name.$pn : $($d -join '; ')")
            $propDiffs++
        }
        elseif ($ShowOk) {
            $lines.Add("PROP-OK         $name.$pn")
        }
    }
}

# tables only in old
foreach ($name in ($oldT.Keys | Sort-Object)) {
    if (-not $newT.ContainsKey($name)) {
        $lines.Add("TABLE-ONLY-OLD  $name")
        $tableDiffs++
    }
}

$lines | ForEach-Object { $_ }
""
"SUMMARY tablesOld=$($oldT.Count) tablesNew=$($newT.Count) tableDiffs=$tableDiffs propDiffs=$propDiffs"
