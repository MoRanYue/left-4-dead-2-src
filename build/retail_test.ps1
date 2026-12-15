param([int]$ClientWait = 45, [string]$ConnectAddr = '172.17.0.1:23462', [switch]$NoStage, [switch]$NoSrv, [switch]$KeepClient)
$ErrorActionPreference = 'Continue'
$root = 'D:\GITHUB\left-4-dead-2'
$ds = 'D:\SteamLibrary\steamapps\common\Left 4 Dead 2 Dedicated Server'
$sb = Join-Path $root 'sandbox'
$slog = Join-Path $ds 'left4dead2\console.log'
$clog = Join-Path $sb 'left4dead2\console.log'
if (-not $NoStage) {
    Copy-Item (Join-Path $root 'engine\Release\engine.dll') (Join-Path $sb 'bin\engine.dll') -Force
    if (Test-Path (Join-Path $root 'engine\Release\engine.pdb')) { Copy-Item (Join-Path $root 'engine\Release\engine.pdb') (Join-Path $sb 'bin\engine.pdb') -Force }
}
if (Test-Path $clog) { Move-Item $clog (Join-Path $sb 'left4dead2\console.prev.log') -Force }
Get-Process -Name left4dead2 -ErrorAction SilentlyContinue | ForEach-Object { try { $_.Kill() } catch {} }
$srcdsStart = (Get-Content $slog | Measure-Object -Line).Lines
if (-not $NoSrv) {
    Get-Process -Name srcds -ErrorAction SilentlyContinue | ForEach-Object { try { $_.Kill() } catch {} }
    Start-Sleep -Seconds 2
    $srcdsStart = (Get-Content $slog | Measure-Object -Line).Lines
    $p = Start-Process -FilePath (Join-Path $ds 'srcds.exe') -ArgumentList '-console','-condebug','-insecure','-game','left4dead2','-ip','0.0.0.0','-port','23462','-maxplayers','18','+map','c2m1_highway' -WorkingDirectory $ds -PassThru
    Write-Host "srcds pid=$($p.Id) startLine=$srcdsStart"
    Start-Sleep -Seconds 25
} else { Start-Sleep -Seconds 2 }
$new = @(); $all = Get-Content $slog; if ($all.Count -gt $srcdsStart) { $new = $all[$srcdsStart..($all.Count - 1)] }
Write-Host "srcds new lines=$($new.Count) cvar-set=$([bool]($new -match 'Changed cvar "sv_sendtables" to "1"'))"
$c = Start-Process -FilePath (Join-Path $sb 'left4dead2.exe') -ArgumentList '-game','left4dead2','-steam','-insecure','-novid','-windowed','-console','-condebug','-retailcompat','-multirun','+connect',$ConnectAddr -WorkingDirectory $sb -PassThru
Write-Host "client pid=$($c.Id) connect=$ConnectAddr"
$done = $false
for ($i = 0; $i -lt [int]($ClientWait / 3) -and -not $done; $i++) {
    Start-Sleep -Seconds 3
    if ($c.HasExited) { $done = $true; break }
    if (Test-Path $clog) { $x = Get-Content $clog -Raw -Encoding UTF8; if ($x -match '\[evt\]') { $done = $true } }
}
Write-Host "done=$done exited=$($c.HasExited)"
if (Test-Path $clog) {
    $l = Get-Content $clog -Encoding UTF8
    Write-Host "client lines=$($l.Count)"
    $k = ($l | Select-String -Pattern 'Connected to' | Select-Object -First 1).LineNumber
    if ($k) { $l[($k - 1)..($l.Count - 1)] | Where-Object { $_ -match '^\[ovf\]|\[cprop\]|\[ovf\] bytes|^\[evt\]|\[cls\]|\[msg\]' } | Select-Object -First 40 | ForEach-Object { $_.Substring(0, [Math]::Min(240, $_.Length)) } }
    '---- [otr] tail for DT_TerrorPlayer ----'
    $l | Where-Object { $_ -match '^\[otr\] DT_TerrorPlayer' } | Select-Object -Last 26 | ForEach-Object { $_.Substring(0, [Math]::Min(160, $_.Length)) }
    '---- [otr] call summary (table -> count, last bit) ----'
    $l | Where-Object { $_ -match '^\[otr\]' } | ForEach-Object { if ($_ -match '^\[otr\] (\S+) old idx=(-?\d+) bit=(\d+)') { [pscustomobject]@{ T = $matches[1]; I = [int]$matches[2]; B = [int]$matches[3] } } } | Group-Object T | Sort-Object Count -Descending | Select-Object -First 8 | ForEach-Object { "{0} x{1}" -f $_.Name, $_.Count }
}
'---- srcds new matching ----'
$all = Get-Content $slog; if ($all.Count -gt $srcdsStart) { $all[($srcdsStart)..($all.Count - 1)] | Where-Object { $_ -match 'Client|STEAMAUTH|Dropped|hibernat' } | Select-Object -First 10 | ForEach-Object { 'SRV: ' + $_.Substring(0, [Math]::Min(180, $_.Length)) } }
'---- veh non-benign ----'
if (Test-Path (Join-Path $sb 'veh_crash.log')) { $v = Get-Content (Join-Path $sb 'veh_crash.log'); $bad = @($v | Where-Object { $_ -match '^\[veh\] #' -and $_ -notmatch 'code=0x40010006' }); "veh bytes=$((Get-Item (Join-Path $sb 'veh_crash.log')).Length) lines=$($v.Count) nonBenign=$($bad.Count)"; $bad | Select-Object -First 2 | ForEach-Object { $_.Substring(0, [Math]::Min(200, $_.Length)) } }
if (-not $KeepClient -and -not $c.HasExited) { try { $c.Kill() } catch {} }
if (-not $NoSrv) { Get-Process -Name srcds -ErrorAction SilentlyContinue | ForEach-Object { try { $_.Kill() } catch {} } }
Write-Host 'done'
