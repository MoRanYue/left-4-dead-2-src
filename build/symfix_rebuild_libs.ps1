# Rebuild the 2013 prebuilt static libraries that contain inlined CUtlSymbol code, so they
# use the widened 32-bit UtlSymId_t ABI. Outputs are copied to build\rebuilt_libs\, which
# build_module.ps1 overlays onto the shadow library directory for every module link.
# The build also overwrites the tracked copies under lib\public, so run `git restore lib/public`
# afterwards. vgui_controls.lib needs one manual step (see build\SANDBOX.md section 18).
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$harness = Join-Path $PSScriptRoot 'build_module.ps1'
$overlay = Join-Path $PSScriptRoot 'rebuilt_libs'
$vpc = Join-Path $root 'devtools\bin\vpc.exe'
New-Item -ItemType Directory -Force -Path $overlay | Out-Null

$libs = @(
    @('tier1', 'tier1', 'lib\public\tier1.lib'),
    @('dmxloader', 'Dmxloader', 'lib\public\dmxloader.lib'),
    @('particles', 'particles', 'lib\public\particles.lib'),
    @('responselib', 'responselib', 'lib\public\responselib.lib'),
    @('particles_server', 'particles_server', 'lib\public\particles_server.lib'),
    @('vgui2\vgui_surfacelib', 'vgui_surfacelib', 'lib\public\vgui_surfacelib.lib')
)
foreach ($l in $libs) {
    $dir = $l[0]; $proj = $l[1]; $out = Join-Path $root $l[2]
    $hasProj = @(Get-ChildItem -LiteralPath (Join-Path $root $dir) -Filter '*.vcxproj' -ErrorAction SilentlyContinue).Count -gt 0
    if (-not $hasProj) {
        & $vpc /f /define:VS2012 "+$proj" '/left4dead2' | Out-Null
    }
    # The tracked lib\public\*.lib files may have been restored by git after an earlier run and
    # carry a fresh timestamp, which makes MSBuild treat the archive as up to date. Delete the
    # output so the link step always runs from the already compiled objects.
    if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Force }
    # Invoked through -Command so that -VpcArgs receives a real two-element array.
    $log = Join-Path $PSScriptRoot ('symfix_lib_' + ($dir -replace '\\', '_') + '.log')
    $cmd = "& '$harness' -ProjectDir '$dir' -VpcArgs '+$proj','/left4dead2' -DropChromeHtml *> '$log'; exit `$LASTEXITCODE"
    & pwsh -NoProfile -Command $cmd
    if ($LASTEXITCODE -ne 0) { throw "build failed: $dir (+$proj) exit=$LASTEXITCODE (see $log)" }
    Copy-Item -LiteralPath $out -Destination (Join-Path $overlay (Split-Path -Leaf $out)) -Force
    Write-Host "overlay <- $($l[2])"
}
Write-Host 'Static library overlay complete. Restore tracked lib\public outputs with: git restore lib/public'
