param([string]$Ds = 'D:\SteamLibrary\steamapps\common\Left 4 Dead 2 Dedicated Server', [string]$Ctl = 'D:\GITHUB\left-4-dead-2\build\srcds_ctl.txt')
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = Join-Path $Ds 'srcds.exe'
$psi.Arguments = '-game left4dead2 -insecure -console -condebug +map c1m1_hotel +sv_lan 1 +hostport 27017 +maxplayers 4'
$psi.WorkingDirectory = $Ds
$psi.UseShellExecute = $false
$psi.RedirectStandardInput = $true
$psi.CreateNoWindow = $false
$p = [System.Diagnostics.Process]::Start($psi)
Write-Host "srcds pid=$($p.Id)"
if (Test-Path $Ctl) { Remove-Item $Ctl -Force }
while (-not $p.HasExited) {
  if (Test-Path $Ctl) {
    Start-Sleep -Milliseconds 120
    $lines = Get-Content $Ctl -ErrorAction SilentlyContinue
    Remove-Item $Ctl -Force -ErrorAction SilentlyContinue
    foreach ($l in $lines) { if ($l.Trim()) { $p.StandardInput.WriteLine($l); $p.StandardInput.Flush(); Write-Host ">> $l" } }
  }
  Start-Sleep -Milliseconds 150
}
Write-Host "srcds exited"
