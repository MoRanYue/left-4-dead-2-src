<#
.SYNOPSIS
    Generate a VPC project and build it with a modern MSVC toolset.

.DESCRIPTION
    Shared harness used to bring the leaked Left 4 Dead 2 tree up under VS 2026 (v145).
    For one module it:
      1. runs devtools\bin\vpc.exe to (re)generate the .vcxproj(s),
      2. patches the generated project: toolset, CEG/DRM + mingle/ceg build events,
         optional Chrome HTML support, /SAFESEH:NO, legacy stdio libs,
      3. creates byte-patched shadow copies of the prebuilt VC10 libraries
         (blanking `/FAILIFMISMATCH:"_MSC_VER=1600"` in place) and points the
         project at them - the repository binaries are never modified,
      4. builds with MSBuild and prints unresolved-symbol / error summaries.

    Nothing in the repository is modified except the generated project files
    (untracked), the module's `_libs_patched` directory and build outputs.

.EXAMPLE
    pwsh build\build_module.ps1 -ProjectDir engine -VpcArgs '+engine','/left4dead2'

.EXAMPLE
    pwsh build\build_module.ps1 -ProjectDir vgui2\src -VpcArgs '+vgui_dll','/left4dead2' -NoCeg
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$ProjectDir,                       # directory (relative to repo root) holding the .vpc

    [Parameter(Mandatory)]
    [string[]]$VpcArgs,                        # e.g. '+engine','/left4dead2'

    [string]$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$Define   = 'VS2012',
    [string]$Toolset  = 'v145',
    [string]$Configuration = 'Release',
    [string]$Platform = 'Win32',
    [switch]$DropChromeHtml,
    [switch]$NoPatch,
    [switch]$DryRun,
    [switch]$KeepEvents,                      # keep Pre/Post build events (debugging VPC scripts)
    [int]$MsBuildCpu = 8
)

$ErrorActionPreference = 'Stop'
function Step([string]$T) { Write-Host "==> $T" -ForegroundColor Cyan }

$root      = (Resolve-Path $RepoRoot).Path
$projDir   = (Resolve-Path (Join-Path $root $ProjectDir)).Path
$vpc       = Join-Path $root 'devtools\bin\vpc.exe'
$shadow    = Join-Path $projDir '_libs_patched'
$iobLib    = Join-Path $root 'build\compat\iob_compat.lib'
$stamp     = Get-Date

# ---- MSBuild discovery (vswhere -all: this machine's VS is an incomplete install) ----
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsPath = $null
if (Test-Path $vswhere) {
    $instances = & $vswhere -all -products * -property installationPath
    $vsPath = $instances | Where-Object { $_ -and (Test-Path (Join-Path $_ 'MSBuild\Current\Bin\MSBuild.exe')) } |
              Select-Object -First 1
}
if (-not $vsPath) {
    $roots = @((Join-Path $env:ProgramFiles 'Microsoft Visual Studio'),
               (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio'),
               'E:\Programs\Microsoft Visual Studio') | Where-Object { Test-Path $_ }
    $found = $roots | ForEach-Object {
        Get-ChildItem $_ -Recurse -Depth 4 -Filter MSBuild.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\MSBuild\\Current\\Bin\\MSBuild\.exe$' }
    } | Select-Object -First 1
    if ($found) { $vsPath = $found.FullName -replace '\\MSBuild\\Current\\Bin\\MSBuild\.exe$', '' }
}
if (-not $vsPath) { throw 'Visual Studio / MSBuild not found.' }
$msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe'
Step "MSBuild: $msbuild"

# ---- 1. run VPC -------------------------------------------------------------
$before = @(Get-ChildItem $projDir -Filter *.vcxproj -ErrorAction SilentlyContinue)
Step ("VPC: vpc /f /define:{0} {1}" -f $Define, ($VpcArgs -join ' '))
Get-ChildItem Env: | Where-Object { $_.Name -match '^(https?|no)_proxy$' } |
    ForEach-Object { Remove-Item "Env:$($_.Name)" -ErrorAction SilentlyContinue }
Push-Location $root
try { & $vpc /f "/define:$Define" @VpcArgs | Out-Null }
finally { Pop-Location }

$after = @(Get-ChildItem $projDir -Filter *.vcxproj -ErrorAction SilentlyContinue)
$newProjs = $after | Where-Object { $before.FullName -notcontains $_.FullName }
if (-not $newProjs) { $newProjs = $after }
if (-not $newProjs) { throw "VPC did not generate a .vcxproj under $projDir" }
$newProjs | ForEach-Object { Step ("Project: {0}" -f $_.FullName) }

# ---- 2. patch the generated project(s) -------------------------------------
function Repair-Project([string]$projFile) {
    $xml = Get-Content $projFile -Raw
    $libRels = [regex]::Matches($xml, '<Library Include="([^"]+)"') |
               ForEach-Object { $_.Groups[1].Value }
    $type = if ($xml -match '<ConfigurationType>([^<]+)</ConfigurationType>') { $Matches[1] } else { 'Application' }

    $xml = $xml.Replace('<PlatformToolset>v100</PlatformToolset>', "<PlatformToolset>$Toolset</PlatformToolset>")
    $xml = $xml.Replace('<PlatformToolset>v110</PlatformToolset>', "<PlatformToolset>$Toolset</PlatformToolset>")
    # Sources are UTF-8 now: the system ANSI code page is not UTF-8, so pass /source-charset:utf-8 to cl.
    $xml = [regex]::Replace($xml, '(<AdditionalOptions[^>]*>)([^<]*)</AdditionalOptions>', {
        param($m)
        if ($m.Groups[2].Value -match '^/MP' -and $m.Value -notmatch 'source-charset') { $m.Groups[1].Value + '/source-charset:utf-8 ' + $m.Groups[2].Value + '</AdditionalOptions>' } else { $m.Value }
    })
    $rcShimDir = Join-Path $root 'build\rcshim'
    if ((Test-Path $rcShimDir) -and $xml.Contains('<ResourceCompile>')) {
        $xml = $xml.Replace('<ResourceCompile>', "<ResourceCompile>`r`n      <AdditionalIncludeDirectories>$rcShimDir;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>")
    }

    if (-not $NoPatch) {
        $xml = $xml.Replace(';USE_CEG', '').Replace('USE_CEG;', '')
        if ($DropChromeHtml) {
            $xml = $xml.Replace(';ENABLE_CHROMEHTMLWINDOW', '').Replace('ENABLE_CHROMEHTMLWINDOW;', '')
        }
        $xml = $xml.Replace(';ceglib.lib', '').Replace('ceglib.lib;', '')
        $xml = $xml.Replace(';..\..\devtools\bin\ceg\A4ABE88C-9326-44d8-9CB7-B010AA12644F', '')

        if (-not $KeepEvents) {
            # Drop every build event: the CEG/mingle steps need the absent devtools\bin\ceg,
            # and copy/sign steps aim at ..\..\game\bin (a retail install or nothing).
            $xml = [regex]::Replace($xml, '(?s)\s*<(PreBuildEvent|PreLinkEvent|PostBuildEvent)(?:\s[^>]*)?>(?:(?!</\1>).)*?</\1>', '')
            $xml = [regex]::Replace($xml, '<(PreBuildEvent|PreLinkEvent|PostBuildEvent)UseInBuild>true<', '<$1UseInBuild>false<')
        }
        $xml = [regex]::Replace($xml, '(?s)\s*<FunctionOrder>.*?</FunctionOrder>', '')

        $xml = $xml.Replace('<AdditionalOptions> /ignore:4221</AdditionalOptions>',
                            '<AdditionalOptions> /ignore:4221 /SAFESEH:NO</AdditionalOptions>')
        $extraLibs = ';legacy_stdio_definitions.lib;legacy_stdio_wide_specifiers.lib'
        if (Test-Path $iobLib) { $extraLibs += ';' + $iobLib }
        $xml = [regex]::Replace($xml, '(<AdditionalDependencies>[^<]*?)</AdditionalDependencies>',
                                { param($m) if ($m.Groups[1].Value -match 'legacy_stdio') { $m.Value } else { $m.Groups[1].Value + $extraLibs + '</AdditionalDependencies>' } })
        if ($Platform -eq 'Win32') {
            # Some 2013 VPC scripts lost their [$X360] guards; console-only libs never exist on PC.
            $xml = [regex]::Replace($xml, ';(xgraphics|xmaencoder|xapilib|d3d9d)\.lib', '')
        }
        if ($DropChromeHtml) {
            $xml = [regex]::Replace($xml, '\s*<Library Include="[^"]*libprotobuf\.lib" />', '')
        }
    }

    # ---- 3. shadow copies of prebuilt VC10 libraries ----
    $rewrites = [ordered]@{}
    New-Item -ItemType Directory -Force -Path $shadow | Out-Null
    foreach ($rel in $libRels) {
        $full = Join-Path $projDir $rel
        if (-not (Test-Path $full)) { Write-Warning "Missing prebuilt library: $full"; continue }
        $name = [IO.Path]::GetFileName($full)
        $dst  = Join-Path $shadow $name
        # Libraries rebuilt from this tree (e.g. tier1.lib after the 32-bit CUtlSymbol
        # ABI change) take precedence over the 2013 prebuilt library of the same name.
        $overlay = Join-Path $root ('build\rebuilt_libs\' + $name)
        if (Test-Path $overlay) {
            Copy-Item -LiteralPath $overlay -Destination $dst -Force
            $rewrites[$rel] = '_libs_patched\' + $name
            continue
        }
        $bytes = [IO.File]::ReadAllBytes($full)
        $pat = [Text.Encoding]::ASCII.GetBytes('/FAILIFMISMATCH:"_MSC_VER=1600"')
        $n = 0
        for ($i = 0; $i -le $bytes.Length - $pat.Length; $i++) {
            $ok = $true
            for ($j = 0; $j -lt $pat.Length; $j++) { if ($bytes[$i + $j] -ne $pat[$j]) { $ok = $false; break } }
            if ($ok) { for ($j = 0; $j -lt $pat.Length; $j++) { $bytes[$i + $j] = 0x20 }; $n++ }
        }
        [IO.File]::WriteAllBytes($dst, $bytes)
        $rewrites[$rel] = '_libs_patched\' + $name
    }
    foreach ($rel in $rewrites.Keys) {
        $xml = $xml.Replace('Include="' + $rel + '"', 'Include="' + $rewrites[$rel] + '"')
    }

    # DropBareShadowLibs: a few .vpc files repeat a shadowed library name in AdditionalDependencies
    # (vguimatsurface.vpc: "vgui_surfacelib.lib nvtc.lib").  A bare name is resolved through LIBPATH
    # to the 2013 prebuilt lib in lib\public and would be linked *before* the rebuilt _libs_patched copy.
    # Remove those bare names here; the rebuilt library is already linked through the Library items.
    # 2026-12-15: widened to every library that now has a rebuilt overlay in build\rebuilt_libs
    # (32-bit UtlSymId_t ABI).  A bare name would otherwise resolve through LIBPATH to the
    # stale 2013 prebuilt copy in lib\public and be linked before the overlay.
    $shadowNames = @('tier0','vstdlib','tier1','tier2','tier3','vgui_controls','vgui_surfacelib','dmxloader','particles','responselib','particles_server','matchmakingbase','appframework','bitmap','choreoobjects','matsys_controls','raytrace','shaderlib','videocfg','vpklib','vtf')
    $xml = [regex]::Replace($xml, '(?is)(<AdditionalDependencies[^>]*>)([^<]*)(</AdditionalDependencies>)', {
        param($m)
        $v = $m.Groups[2].Value
        foreach ($n in $shadowNames) { $v = [regex]::Replace($v, '(?i)(^|;|\s)' + [regex]::Escape($n) + '\.lib(?=;|\s|$)', '$1') }
        $v = $v -replace ';;+', ';'
        $m.Groups[1].Value + $v + $m.Groups[3].Value
    })
    Set-Content -Path $projFile -Value $xml -NoNewline
    return [pscustomobject]@{ File = $projFile; Type = $type; Libs = $libRels.Count; Shadow = $rewrites.Count }
}

$patched = foreach ($p in $newProjs) { Repair-Project $p.FullName }
$patched | ForEach-Object { Step ("Patched: {0} (type={1}, libs={2}, shadow={3})" -f $_.File, $_.Type, $_.Libs, $_.Shadow) }

if ($DryRun) { Step 'Dry run: stopping before MSBuild.'; return }

# ---- 4. build ---------------------------------------------------------------
Get-ChildItem Env: | Where-Object { $_.Name -match '^(https?|no)_proxy$' } |
    ForEach-Object { Remove-Item "Env:$($_.Name)" -ErrorAction SilentlyContinue }


# .rc files written for VS2010 include MFC afxres.h; provide a shim through the RC/cl INCLUDE path.
$rcShim = Join-Path $root 'build\rcshim'
if (Test-Path $rcShim) { $env:INCLUDE = "$rcShim;$env:INCLUDE" }
$failed = @()
foreach ($p in $patched) {
    Step ("Building {0}" -f (Split-Path $p.File -Leaf))
    & $msbuild $p.File /t:Build /p:Configuration=$Configuration /p:Platform=$Platform `
        /p:PlatformToolset=$Toolset /m:$MsBuildCpu /v:m /nologo /clp:ErrorsOnly
    $code = $LASTEXITCODE
    if ($code -ne 0) { $failed += (Split-Path $p.File -Leaf) }
}
if ($failed.Count -gt 0) {
    Write-Host ("`nFAILED: {0}" -f ($failed -join ', ')) -ForegroundColor Red
    exit 1
}
Step 'All projects built.'
