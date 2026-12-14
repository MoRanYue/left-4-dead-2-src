<#
.SYNOPSIS
    Build game/client (client.dll) of the leaked Left 4 Dead 2 source tree with a modern MSVC toolset.

.DESCRIPTION
    The tree ships with VS2010-era VPC projects and prebuilt VC10 static libraries.
    This script:
      1. regenerates game/client/client_left4dead2.vcxproj with VPC,
      2. patches the generated project for a modern toolset (v145) and removes the
         CEG/DRM, Chrome HTML and mingle post-build steps (their vendor files are absent),
      3. creates patched copies of the prebuilt VC10 libraries in game/client/_libs_patched
         (the only edit: the `_MSC_VER=1600` fail-if-mismatch directive is blanked with
         spaces, so the linker accepts them; every other byte is untouched),
      4. compiles + links with MSBuild.

    Prerequisites: the VPC-generated project expects a Visual Studio with x86 C++
    tools (tested: VS 2026 / MSVC 14.51, toolset v145) and a Windows SDK.

.EXAMPLE
    pwsh -File build\build_client_vs2026.ps1
#>
[CmdletBinding()]
param(
    [string]$RepoRoot       = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$Toolset        = 'v145',
    [string]$Configuration  = 'Release',
    [string]$Platform       = 'Win32',
    [switch]$SkipVpc,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'

function Step([string]$Text) { Write-Host "==> $Text" -ForegroundColor Cyan }

# --- 1. locate MSBuild -------------------------------------------------------
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe not found; install Visual Studio with the C++ workload first."
}
$vsPath = $null
if (Test-Path $vswhere) {
    # -all: this machine has an incomplete/canceled VS 2026 install whose state makes
    # vswhere hide it from -latest, yet the C++ tools are fully usable.
    $instances = & $vswhere -all -products * -property installationPath
    $vsPath = $instances | Where-Object {
        $_ -and (Test-Path (Join-Path $_ 'MSBuild\Current\Bin\MSBuild.exe'))
    } | Select-Object -First 1
}
if (-not $vsPath) {
    # Fallback: scan the usual install roots for an MSBuild.
    $roots = @(
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio'),
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio'),
        'E:\Programs\Microsoft Visual Studio'
    ) | Where-Object { Test-Path $_ }
    $found = $roots | ForEach-Object {
        Get-ChildItem $_ -Recurse -Depth 4 -Filter MSBuild.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\MSBuild\\Current\\Bin\\MSBuild\.exe$' }
    } | Select-Object -First 1
    if ($found) {
        $vsPath = $found.FullName -replace '\\MSBuild\\Current\\Bin\\MSBuild\.exe$', ''
    }
}
if (-not $vsPath) { throw "No Visual Studio installation with MSBuild found." }
$msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe'
if (-not (Test-Path $msbuild)) { throw "MSBuild not found at $msbuild" }
Step "Visual Studio: $vsPath"
Step "MSBuild: $msbuild"

$clientDir = Join-Path $RepoRoot 'game\client'
$proj      = Join-Path $clientDir 'client_left4dead2.vcxproj'
$outDir    = Join-Path $clientDir "$($Configuration)_left4dead2"
$shadow    = Join-Path $clientDir '_libs_patched'
$vpc       = Join-Path $RepoRoot 'devtools\bin\vpc.exe'

if ($Clean) {
    Step 'Cleaning previous outputs'
    foreach ($p in @($outDir, $shadow, $proj, "$proj.filters", "$proj.vpc_crc", "$proj.vpc.sentinel")) {
        Remove-Item -Recurse -Force $p -ErrorAction SilentlyContinue
    }
}

# --- 2. generate the VPC project ---------------------------------------------
if (-not $SkipVpc) {
    Step 'Running VPC (define:VS2012, +client /left4dead2)'
    Push-Location $RepoRoot
    try { & $vpc /f /define:VS2012 +client /left4dead2 /mksln client_vs2026.sln | Out-Null }
    finally { Pop-Location }
}
if (-not (Test-Path $proj)) { throw "VPC did not produce $proj" }

# --- 3. patch the generated project -----------------------------------------
Step "Patching $proj for toolset $Toolset"
$xml = Get-Content $proj -Raw

# Collect the prebuilt libraries before the paths are rewritten.
$libRels = [regex]::Matches($xml, '<Library Include="([^"]+)"') |
           ForEach-Object { $_.Groups[1].Value }
if (-not $libRels) { throw 'No <Library> items found in the generated project.' }

$toolsetMatches = [regex]::Matches($xml, '<PlatformToolset>v110</PlatformToolset>').Count
$xml = $xml.Replace('<PlatformToolset>v110</PlatformToolset>', "<PlatformToolset>$Toolset</PlatformToolset>")

# Sources are UTF-8 now: the system ANSI code page is not UTF-8, so pass /source-charset:utf-8 to cl.
$xml = [regex]::Replace($xml, '(<AdditionalOptions[^>]*>)([^<]*)</AdditionalOptions>', {
    param($m)
    if ($m.Groups[2].Value -match '^/MP' -and $m.Value -notmatch 'source-charset') { $m.Groups[1].Value + '/source-charset:utf-8 ' + $m.Groups[2].Value + '</AdditionalOptions>' } else { $m.Value }
})

# DRM / vendor features whose inputs are not in the tree.
$xml = $xml.Replace(';USE_CEG', '').Replace('USE_CEG;', '')
$xml = $xml.Replace(';ENABLE_CHROMEHTMLWINDOW', '').Replace('ENABLE_CHROMEHTMLWINDOW;', '')
$xml = $xml.Replace(';ceglib.lib', '').Replace('ceglib.lib;', '')
$xml = [regex]::Replace($xml, '(?s)\s*<PreLinkEvent>.*?</PreLinkEvent>', '')
$xml = [regex]::Replace($xml, '(?s)\s*<PreBuildEvent>.*?</PreBuildEvent>', '')
$xml = [regex]::Replace($xml, '(?s)\s*<PostBuildEvent>.*?</PostBuildEvent>', '')
$xml = [regex]::Replace($xml, '(?s)\s*<FunctionOrder>.*?</FunctionOrder>', '')
$xml = $xml.Replace(';..\..\devtools\bin\ceg\A4ABE88C-9326-44d8-9CB7-B010AA12644F', '')

# Linker tweaks: old static libs carry non-SAFESEH objects and reference the
# legacy printf family, which now lives in legacy_stdio_definitions.lib.
$xml = $xml.Replace('<AdditionalOptions> /ignore:4221</AdditionalOptions>',
                    '<AdditionalOptions> /ignore:4221 /SAFESEH:NO</AdditionalOptions>')
$xml = $xml.Replace(';winmm.lib;</AdditionalDependencies>',
                    ';winmm.lib;legacy_stdio_definitions.lib;legacy_stdio_wide_specifiers.lib;</AdditionalDependencies>')
$xml = $xml.Replace('<LinkErrorReporting>PromptImmediately</LinkErrorReporting>',
                    '<LinkErrorReporting>NoErrorReport</LinkErrorReporting>')

# Drop protobuf: without ENABLE_CHROMEHTMLWINDOW the HTML controls are never
# pulled in, and the VC10 libprotobuf.lib would otherwise inject removed STL symbols.
$xml = [regex]::Replace($xml, '\s*<Library Include="[^"]*libprotobuf\.lib" />', '')

# --- 4. patched shadow copies of the prebuilt VC10 libraries ------------------
Step "Creating patched library copies in $shadow"
New-Item -ItemType Directory -Force -Path $shadow | Out-Null
$pattern = [Text.Encoding]::ASCII.GetBytes('/FAILIFMISMATCH:"_MSC_VER=1600"')

function Copy-PatchedLib([string]$src, [string]$dst) {
    $bytes = [IO.File]::ReadAllBytes($src)
    $n = 0
    for ($i = 0; $i -le $bytes.Length - $pattern.Length; $i++) {
        $ok = $true
        for ($j = 0; $j -lt $pattern.Length; $j++) {
            if ($bytes[$i + $j] -ne $pattern[$j]) { $ok = $false; break }
        }
        if ($ok) {
            for ($j = 0; $j -lt $pattern.Length; $j++) { $bytes[$i + $j] = 0x20 }
            $n++
        }
    }
    [IO.File]::WriteAllBytes($dst, $bytes)
    return $n
}

$rewrites = @{}
foreach ($rel in $libRels) {
    $full = Join-Path $clientDir $rel
    if (-not (Test-Path $full)) { throw "Missing prebuilt library: $full" }
    $name = [IO.Path]::GetFileName($full)
    $dst  = Join-Path $shadow $name
    $patched = Copy-PatchedLib $full $dst
    if ($patched -gt 0) { Write-Host ("    {0,-24} blanked {1} fail-if-mismatch directive(s)" -f $name, $patched) }
    $rewrites[$rel] = '_libs_patched\' + $name
}
foreach ($rel in $rewrites.Keys) {
    $xml = $xml.Replace('Include="' + $rel + '"', 'Include="' + $rewrites[$rel] + '"')
}

Set-Content -Path $proj -Value $xml -NoNewline

# --- 5. build ----------------------------------------------------------------
Step "Building $Configuration|$Platform with PlatformToolset=$Toolset"
Get-ChildItem Env: | Where-Object { $_.Name -match '^(https?|no)_proxy$' } |
    ForEach-Object { Remove-Item "Env:$($_.Name)" -ErrorAction SilentlyContinue }

& $msbuild $proj /t:Build /p:Configuration=$Configuration /p:Platform=$Platform `
    /p:PlatformToolset=$Toolset /m:8 /v:m /nologo
$exit = $LASTEXITCODE

$dll = Join-Path $outDir 'client.dll'
if ($exit -ne 0) { throw "Build failed with exit code $exit" }
if (-not (Test-Path $dll)) { throw "Build reported success but $dll is missing" }
Step ("Done: {0} ({1:N0} bytes, toolset {2}, {3} project(s) regenerated)" -f $dll, (Get-Item $dll).Length, $Toolset, $toolsetMatches)
