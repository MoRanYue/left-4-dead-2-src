# Rebuild every self-built L4D2 module after the 32-bit CUtlSymbol (UtlSymId_t) ABI change.
$root = 'D:\GITHUB\left-4-dead-2'
Set-Location $root
$status = Join-Path $root 'build\symfix_status.txt'
$mods = @(
    @('tier1','tier1'), @('tier0','tier0'), @('vstdlib','vstdlib'),
    @('vgui2\vgui_controls','vgui_controls'),
    @('materialsystem','materialsystem'), @('materialsystem\shaderapidx9','shaderapidx9'),
    @('materialsystem\stdshaders','stdshader_dx9'), @('studiorender','studiorender'),
    @('vgui2\src','vgui_dll'), @('vguimatsurface','vguimatsurface'), @('gameui','gameui'),
    @('filesystem','filesystem_stdio'), @('inputsystem','inputsystem'),
    @('soundsystem','soundsystem'), @('soundemittersystem','soundemittersystem'),
    @('datacache','datacache'), @('scenefilecache','scenefilecache'),
    @('utils\bsppack','bsppack'), @('launcher','launcher'), @('matchmaking','matchmaking'),
    @('serverbrowser','serverbrowser'), @('vscript','vscript'), @('avi','valve_avi'),
    @('engine\voice_codecs\speex','vaudio_speex'), @('engine','engine'),
    @('game\client','client'), @('game\server','server')
)
$harness = Join-Path $root 'build\build_module.ps1'
foreach ($m in $mods) {
    $dir = $m[0]; $proj = $m[1]
    $safe = ($dir -replace '\\','_')
    $log = Join-Path $root "build\symfix_$safe.log"
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $cmd = "& '$harness' -ProjectDir '$dir' -VpcArgs '+$proj','/left4dead2' -DropChromeHtml *> '$log'; exit `$LASTEXITCODE"
    & pwsh -NoProfile -Command $cmd
    $code = $LASTEXITCODE
    $line = "SYMFIX $dir / +$proj EXIT=$code secs=$([int]$sw.Elapsed.TotalSeconds)"
    $line | Add-Content $status
    Write-Output $line
}
'ALLDONE' | Add-Content $status
'ALLDONE'
