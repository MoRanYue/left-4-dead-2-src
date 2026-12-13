<#
.SYNOPSIS
    Build and launch a Left 4 Dead 2 sandbox that reuses a retail install as a
    read-only asset source. The retail directory is never written to.

.DESCRIPTION
    Layout (see build/SANDBOX.md for the full diagram):

        sandbox\
          left4dead2.exe                  copied from retail (or self-built later)
          bin\                            real dir, retail bin copied + self-built DLL overrides
          left4dead2\                     real dir
            bin\                          real dir, retail game DLLs copied + self-built overrides
            cfg|save|downloads\           real, writable copies of retail
            materials\                    real, writable copy (avoids materials\temp writes to retail)
            screenshots\                  real, empty (writes stay local)
            addons|sound|maps|...\        junctions to retail
          config|platform|update|...\     junctions to retail
          sandbox_manifest.json           generated: DLL provenance, junctions, links

    Directory junctions are used for directories (no admin required on NTFS).
    File symlinks are used for large read-only VPKs when the machine allows it
    (Developer Mode / elevation); otherwise the script fails early with a clear
    message, or copies the VPKs when -AllowAssetCopy is given.

    Safety rules enforced by this script:
      * RetailDir and SandboxDir may not be equal or nested.
      * Every delete/rebuild is restricted to paths inside SandboxDir.
      * Junctions are removed with `cmd /c rmdir`; recursive deletion never
        follows a junction (this is the classic "delete the retail install"
        trap).
      * -Rebuild refuses to touch a non-empty directory that this script did
        not create (no .l4d2-sandbox-marker.json).

.PARAMETER RetailDir
    Retail install root (the directory containing left4dead2.exe). Required
    unless retailDir is present in the config file.

.PARAMETER SandboxDir
    Sandbox root. Default: <repo>\sandbox. Relative values from the config file
    are resolved against the repository root; relative values passed on the
    command line are resolved against the current directory.

.PARAMETER Config
    JSON config path. Default: build\sandbox.json.

.PARAMETER ModuleDir
    Root that contains module directories for self-built output. Default: repo
    root. Each module is scanned at <ModuleDir>\<module>\<configuration>\*.dll
    (configuration defaults to Release_left4dead2).

.PARAMETER Rebuild
    Remove everything the script created inside the sandbox and rebuild the
    junction/link layout and retail baseline from scratch. Refuses to run on a
    non-empty directory that has no sandbox marker.

.PARAMETER NoLaunch
    Build/refresh the sandbox but do not start the game.

.PARAMETER PassThru
    Emit an object with SandboxDir, ManifestPath, Manifest and Process.

.PARAMETER AllowAssetCopy
    If file links cannot be created (no symlink privilege and not the same
    volume), copy the large read-only assets instead. This is explicit because
    copying the VPKs consumes roughly 13.7 GB.

.NOTES
    Requires PowerShell 5.1+ on Windows. Steam must already be running for an
    actual launch (the game calls SteamAPI_Init).

    The default launch includes -game left4dead2. This is not optional for a
    direct launch: launcher.dll defaults to "hl2" and would otherwise look for
    hl2\gameinfo.txt. -insecure keeps VAC/secure mode off for this sandbox.
#>
[CmdletBinding()]
param(
    [string]$RetailDir,
    [string]$SandboxDir = (Join-Path (Split-Path -Parent $PSScriptRoot) 'sandbox'),
    [string]$Config = (Join-Path $PSScriptRoot 'sandbox.json'),
    [string]$ModuleDir = (Split-Path -Parent $PSScriptRoot),
    [switch]$Rebuild,
    [switch]$NoLaunch,
    [switch]$PassThru,
    [switch]$AllowAssetCopy
)

$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# Globals shared by the helpers below.
# ---------------------------------------------------------------------------
$script:RepoRoot = (Split-Path -Parent $PSScriptRoot)
$script:SandboxDir = $null
$script:RetailDir = $null
$script:ModuleDir = $null
$script:AssetLink = 'auto'
$script:AllowAssetCopy = [bool]$AllowAssetCopy
$script:SelfBuilt = [System.Collections.Generic.Dictionary[string, string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$script:JunctionTargets = [System.Collections.Generic.Dictionary[string, string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$script:RealDirs = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$script:AssetModes = [System.Collections.Generic.Dictionary[string, string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$script:AssetTargets = [System.Collections.Generic.Dictionary[string, string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$script:LaunchArgs = [System.Collections.Generic.List[string]]::new()
$script:RootFileSkipPatterns = @(
    'console.log',
    '*.log',
    '*.mdmp',
    '*.dmp',
    '*.tmp',
    '*.idb',
    '*.bat',
    'l4n*',
    'left4neko*',
    'readme_l4n*',
    'to_l4n*'
)

# ---------------------------------------------------------------------------
# Small utilities.
# ---------------------------------------------------------------------------
function Write-Status {
    param([string]$Message)
    Write-Host ('[sandbox] ' + $Message)
}

function Write-Warn {
    param([string]$Message)
    Write-Warning $Message
}

function Resolve-PathFrom {
    param(
        [Parameter(Mandatory = $true)][string]$Base,
        [Parameter(Mandatory = $true)][string]$Path
    )
    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path)
    }
    return [System.IO.Path]::GetFullPath((Join-Path $Base $Path))
}

function Normalize-Directory {
    param([Parameter(Mandatory = $true)][string]$Path)
    $full = [System.IO.Path]::GetFullPath($Path)
    if ($full -match '^[A-Za-z]:\\$') {
        return $full
    }
    return $full.TrimEnd([char]'\', [char]'/')
}

function Test-PathUnder {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Parent
    )
    $p = Normalize-Directory $Path
    $r = Normalize-Directory $Parent
    if ($p.Equals($r, [System.StringComparison]::OrdinalIgnoreCase)) {
        return $false
    }
    $sep = [string][System.IO.Path]::DirectorySeparatorChar
    if ($r.EndsWith($sep)) {
        $prefix = $r
    }
    else {
        $prefix = $r + $sep
    }
    return $p.StartsWith($prefix, [System.StringComparison]::OrdinalIgnoreCase)
}

function Test-SameOrUnder {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Parent
    )
    $p = Normalize-Directory $Path
    $r = Normalize-Directory $Parent
    return $p.Equals($r, [System.StringComparison]::OrdinalIgnoreCase) -or (Test-PathUnder $p $r)
}

function Assert-SandboxEntry {
    param([Parameter(Mandatory = $true)][string]$Path)
    $full = Normalize-Directory $Path
    if (-not (Test-PathUnder $full $script:SandboxDir)) {
        throw "Refusing to modify a path outside the sandbox: $full"
    }
    return $full
}

function Get-SandboxRelative {
    param([Parameter(Mandatory = $true)][string]$Path)
    $full = Normalize-Directory $Path
    if ($full.Equals($script:SandboxDir, [System.StringComparison]::OrdinalIgnoreCase)) {
        return '.'
    }
    if (-not $full.StartsWith($script:SandboxDir, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Path is not under the sandbox: $full"
    }
    $rel = $full.Substring($script:SandboxDir.Length).TrimStart([char]'\', [char]'/')
    return ($rel -replace '\\', '/')
}

function Get-ReparseTarget {
    param([Parameter(Mandatory = $true)][System.IO.FileSystemInfo]$Item)
    $target = $null
    foreach ($name in @('Target', 'LinkTarget')) {
        $prop = $Item.PSObject.Properties[$name]
        if ($null -ne $prop) {
            $value = $prop.Value
            if ($value -is [System.Array]) {
                if ($value.Count -gt 0) { $value = $value[0] }
            }
            if ($null -ne $value -and [string]$value -ne '') {
                $target = [string]$value
                break
            }
        }
    }
    if ($target) {
        try { $target = [System.IO.Path]::GetFullPath($target) } catch { }
    }
    return $target
}

function Test-SameVolume {
    param(
        [Parameter(Mandatory = $true)][string]$Left,
        [Parameter(Mandatory = $true)][string]$Right
    )
    $l = [System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($Left))
    $r = [System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($Right))
    return $l.Equals($r, [System.StringComparison]::OrdinalIgnoreCase)
}

# ---------------------------------------------------------------------------
# Safe deletion: removes junctions without traversing their targets, then
# removes real directories/file trees bottom-up. Only call with sandbox paths.
# ---------------------------------------------------------------------------
function Remove-TreeSafe {
    param([Parameter(Mandatory = $true)][string]$Path)
    $item = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    if ($null -eq $item) {
        return
    }

    if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
        if ($item.PSIsContainer) {
            # Junction / directory symlink: rmdir removes the link itself and
            # never the target directory tree.
            $null = & $env:ComSpec /d /c "rmdir `"$Path`""
            $still = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
            if ($null -ne $still) {
                throw "Failed to remove directory link: $Path"
            }
        }
        else {
            [System.IO.File]::Delete($Path)
        }
        return
    }

    if ($item.PSIsContainer) {
        foreach ($child in @(Get-ChildItem -LiteralPath $Path -Force)) {
            Remove-TreeSafe -Path $child.FullName
        }
        [System.IO.Directory]::Delete($Path, $false)
    }
    else {
        $attrs = [System.IO.File]::GetAttributes($Path)
        if (($attrs -band [System.IO.FileAttributes]::ReadOnly) -ne 0) {
            [System.IO.File]::SetAttributes($Path, $attrs -bxor [System.IO.FileAttributes]::ReadOnly)
        }
        [System.IO.File]::Delete($Path)
    }
}

function Reset-Sandbox {
    $markerName = '.l4d2-sandbox-marker.json'
    $items = @(Get-ChildItem -LiteralPath $script:SandboxDir -Force)
    foreach ($item in $items) {
        if ($item.Name -ieq $markerName) { continue }
        $safe = Assert-SandboxEntry $item.FullName
        Write-Status ("removing " + (Get-SandboxRelative $safe))
        Remove-TreeSafe -Path $safe
    }
}

# ---------------------------------------------------------------------------
# Layout helpers.
# ---------------------------------------------------------------------------
function Ensure-RealDir {
    param([Parameter(Mandatory = $true)][string]$Path)
    $safe = Assert-SandboxEntry $Path
    $item = Get-Item -LiteralPath $safe -Force -ErrorAction SilentlyContinue
    if ($null -ne $item) {
        if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            Remove-TreeSafe -Path $safe
        }
        elseif (-not $item.PSIsContainer) {
            throw "A file already exists where a directory is required: $safe"
        }
    }
    if (-not (Test-Path -LiteralPath $safe)) {
        $null = New-Item -ItemType Directory -Path $safe -Force
    }
    $null = $script:RealDirs.Add($safe)
}

function Ensure-Junction {
    param(
        [Parameter(Mandatory = $true)][string]$Link,
        [Parameter(Mandatory = $true)][string]$Target
    )
    $safeLink = Assert-SandboxEntry $Link
    if (-not (Test-Path -LiteralPath $Target)) {
        throw "Retail directory is missing: $Target"
    }

    $item = Get-Item -LiteralPath $safeLink -Force -ErrorAction SilentlyContinue
    if ($null -ne $item) {
        if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            $current = Get-ReparseTarget -Item $item
            if ($current -and $current.Equals($Target, [System.StringComparison]::OrdinalIgnoreCase)) {
                $script:JunctionTargets[$safeLink] = $Target
                return
            }
            Remove-TreeSafe -Path $safeLink
        }
        else {
            throw "A real file/directory already exists at junction path '$safeLink'. Use -Rebuild after inspecting it."
        }
    }

    $parent = Split-Path -Parent $safeLink
    if (-not (Test-Path -LiteralPath $parent)) {
        $null = New-Item -ItemType Directory -Path $parent -Force
    }
    $null = New-Item -ItemType Junction -Path $safeLink -Target $Target
    $script:JunctionTargets[$safeLink] = $Target
}

function Ensure-LocalFile {
    param([Parameter(Mandatory = $true)][string]$Path)
    $safe = Assert-SandboxEntry $Path
    $item = Get-Item -LiteralPath $safe -Force -ErrorAction SilentlyContinue
    if ($null -ne $item) {
        if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            Remove-TreeSafe -Path $safe
        }
        elseif ($item.PSIsContainer) {
            Remove-TreeSafe -Path $safe
        }
    }
    if (-not (Test-Path -LiteralPath $safe)) {
        $null = New-Item -ItemType File -Path $safe -Force
    }
}

function Copy-RetailFileIfMissing {
    param(
        [Parameter(Mandatory = $true)][string]$Source,
        [Parameter(Mandatory = $true)][string]$Destination
    )
    $safe = Assert-SandboxEntry $Destination
    if (-not (Test-Path -LiteralPath $Source)) { return $false }

    $existing = Get-Item -LiteralPath $safe -Force -ErrorAction SilentlyContinue
    if ($null -ne $existing) {
        if (($existing.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            Remove-TreeSafe -Path $safe
        }
        else {
            return $false
        }
    }

    $parent = Split-Path -Parent $safe
    if (-not (Test-Path -LiteralPath $parent)) {
        $null = New-Item -ItemType Directory -Path $parent -Force
    }
    Copy-Item -LiteralPath $Source -Destination $safe -Force
    $src = Get-Item -LiteralPath $Source -Force
    [System.IO.File]::SetLastWriteTimeUtc($safe, $src.LastWriteTimeUtc)
    return $true
}

function Invoke-Robocopy {
    param(
        [Parameter(Mandatory = $true)][string]$Source,
        [Parameter(Mandatory = $true)][string]$Destination,
        [string[]]$ExcludeFiles = @(),
        [switch]$NoNewer
    )
    if (-not (Test-Path -LiteralPath $Source)) { return }
    if (-not (Test-Path -LiteralPath $Destination)) {
        $null = New-Item -ItemType Directory -Path $Destination -Force
    }
    $rcArgs = @(
        $Source,
        $Destination,
        '/E',
        '/COPY:DAT',
        '/DCOPY:DAT',
        '/R:2',
        '/W:2',
        '/NFL',
        '/NDL',
        '/NJH',
        '/NJS',
        '/NP'
    )
    if ($NoNewer) { $rcArgs += '/XO' }
    if ($ExcludeFiles.Count -gt 0) {
        $rcArgs += '/XF'
        $rcArgs += $ExcludeFiles
    }
    $null = & robocopy @rcArgs
    $code = $LASTEXITCODE
    if ($code -ge 8) {
        throw "robocopy failed with exit code $code ($Source -> $Destination)"
    }
}

# ---------------------------------------------------------------------------
# File links for large read-only assets (VPKs).
# ---------------------------------------------------------------------------
function New-AssetLink {
    param(
        [Parameter(Mandatory = $true)][string]$Link,
        [Parameter(Mandatory = $true)][string]$Target,
        [Parameter(Mandatory = $true)][string]$Mode
    )
    switch ($Mode) {
        'hardlink' {
            $null = New-Item -ItemType HardLink -Path $Link -Target $Target -ErrorAction Stop
            return $true
        }
        'symlink' {
            $null = New-Item -ItemType SymbolicLink -Path $Link -Target $Target -ErrorAction Stop
            return $true
        }
        'copy' {
            Copy-Item -LiteralPath $Target -Destination $Link -Force -ErrorAction Stop
            [System.IO.File]::SetLastWriteTimeUtc($Link, (Get-Item -LiteralPath $Target -Force).LastWriteTimeUtc)
            return $true
        }
        default {
            throw "Unknown asset link mode: $Mode"
        }
    }
}

function Test-SymlinkCapability {
    $probe = Join-Path $script:SandboxDir ('.l4d2-link-probe-' + [guid]::NewGuid().ToString('N'))
    $target = Join-Path $script:RetailDir 'left4dead2\gameinfo.txt'
    try {
        $null = New-Item -ItemType SymbolicLink -Path $probe -Target $target -ErrorAction Stop
        return $true
    }
    catch {
        return $false
    }
    finally {
        if (Get-Item -LiteralPath $probe -Force -ErrorAction SilentlyContinue) {
            Remove-TreeSafe -Path $probe
        }
    }
}

function Ensure-AssetFile {
    param(
        [Parameter(Mandatory = $true)][string]$Link,
        [Parameter(Mandatory = $true)][string]$Target
    )
    $safe = Assert-SandboxEntry $Link
    if (-not (Test-Path -LiteralPath $Target)) {
        throw "Retail asset is missing: $Target"
    }

    $item = Get-Item -LiteralPath $safe -Force -ErrorAction SilentlyContinue
    if ($null -ne $item) {
        if ($item.PSIsContainer) {
            throw "A directory already exists where a file link is required: $safe"
        }
        if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            $current = Get-ReparseTarget -Item $item
            if ($current -and $current.Equals($Target, [System.StringComparison]::OrdinalIgnoreCase)) {
                $script:AssetModes[$safe] = 'symlink'
                $script:AssetTargets[$safe] = $Target
                return
            }
            Remove-TreeSafe -Path $safe
        }
        else {
            # A copy or hardlink left by an earlier run: keep it when it still
            # mirrors the retail file exactly.
            $targetItem = Get-Item -LiteralPath $Target -Force
            if ($item.Length -eq $targetItem.Length -and $item.LastWriteTimeUtc -eq $targetItem.LastWriteTimeUtc) {
                $script:AssetModes[$safe] = 'copy-or-hardlink'
                $script:AssetTargets[$safe] = $Target
                return
            }
            Remove-TreeSafe -Path $safe
        }
    }

    $parent = Split-Path -Parent $safe
    if (-not (Test-Path -LiteralPath $parent)) {
        $null = New-Item -ItemType Directory -Path $parent -Force
    }

    if ($script:AssetLink -eq 'auto') {
        if (Test-SameVolume -Left $safe -Right $Target) {
            $modes = @('hardlink', 'symlink')
        }
        else {
            $modes = @('symlink', 'hardlink')
        }
    }
    else {
        $modes = @($script:AssetLink)
    }

    $lastError = $null
    foreach ($mode in $modes) {
        try {
            $null = New-AssetLink -Link $safe -Target $Target -Mode $mode
            $script:AssetModes[$safe] = $mode
            $script:AssetTargets[$safe] = $Target
            return
        }
        catch {
            $lastError = $_
        }
    }

    if ($script:AllowAssetCopy -and $script:AssetLink -ne 'copy') {
        Write-Warn ("file link unavailable for '$safe'; copying because -AllowAssetCopy was given")
        $null = New-AssetLink -Link $safe -Target $Target -Mode 'copy'
        $script:AssetModes[$safe] = 'copy'
        $script:AssetTargets[$safe] = $Target
        return
    }

    $detail = ''
    if ($null -ne $lastError) { $detail = ' Last error: ' + $lastError.Exception.Message }
    throw ("Could not create a file link for '$safe' -> '$Target'.$detail " +
        'Enable Windows Developer Mode or run elevated so symlinks are allowed, ' +
        'or pass -AllowAssetCopy to copy large assets instead.')
}

# ---------------------------------------------------------------------------
# Config + module discovery.
# ---------------------------------------------------------------------------
function Read-Config {
    if (-not (Test-Path -LiteralPath $Config)) {
        Write-Warn "config file not found, using command-line/default values: $Config"
        return $null
    }
    try {
        return (Get-Content -LiteralPath $Config -Raw -Encoding UTF8 | ConvertFrom-Json)
    }
    catch {
        throw "Failed to parse config '$Config': $($_.Exception.Message)"
    }
}

function Get-DefaultDllDestination {
    param([Parameter(Mandatory = $true)][string]$Name)
    $lower = $Name.ToLowerInvariant()
    if ($lower -match '^(client|server|matchmaking|matchmaking_ds)\.dll$' -or
        $lower -match '^game_shader_generic.*\.dll$') {
        return 'left4dead2\bin'
    }
    return 'bin'
}

function Normalize-DllDestination {
    param([Parameter(Mandatory = $true)][string]$Destination)
    $dest = $Destination.Replace('/', '\')
    if ([System.IO.Path]::IsPathRooted($dest)) {
        throw "DLL destination must be relative to the sandbox: $Destination"
    }
    $parts = $dest.Split('\')
    foreach ($part in $parts) {
        if ($part -eq '..') {
            throw "DLL destination may not contain '..': $Destination"
        }
    }
    if ($dest -notmatch '^(bin|left4dead2\\bin)\\[^\\]+\.dll$') {
        throw "DLL destination must be 'bin\<name>.dll' or 'left4dead2\bin\<name>.dll': $Destination"
    }
    return $dest
}

function Get-ModuleCandidates {
    $candidates = [System.Collections.Generic.Dictionary[string, string]]::new([System.StringComparer]::OrdinalIgnoreCase)

    $modules = @()
    $hasModulesKey = $false
    if ($null -ne $script:ConfigObject) {
        $hasModulesKey = ($null -ne $script:ConfigObject.PSObject.Properties['modules'])
    }

    if ($hasModulesKey) {
        foreach ($entry in @($script:ConfigObject.modules)) {
            if ($null -eq $entry) { continue }
            if ($entry -is [string]) {
                $modules += [pscustomobject]@{
                    Path          = [string]$entry
                    Configuration = 'Release_left4dead2'
                    Destination   = $null
                    Required      = $false
                }
            }
            else {
                $configuration = 'Release_left4dead2'
                if ($entry.PSObject.Properties['configuration'] -and $entry.configuration) {
                    $configuration = [string]$entry.configuration
                }
                $required = $false
                if ($entry.PSObject.Properties['required']) {
                    $required = [bool]$entry.required
                }
                $modules += [pscustomobject]@{
                    Path          = [string]$entry.path
                    Configuration = $configuration
                    Destination   = $(if ($entry.PSObject.Properties['destination']) { [string]$entry.destination } else { $null })
                    Required      = $required
                }
            }
        }
    }
    else {
        # No "modules" key at all: follow the natural default and pick up the
        # client module if it has been built. An explicit empty array means
        # "all retail" and is what the example config uses.
        $modules += [pscustomobject]@{
            Path          = 'game/client'
            Configuration = 'Release_left4dead2'
            Destination   = $null
            Required      = $false
        }
    }

    foreach ($module in $modules) {
        if ([string]::IsNullOrWhiteSpace($module.Path)) {
            throw 'A modules[] entry is missing its "path" field.'
        }
        $moduleRoot = Resolve-PathFrom -Base $script:ModuleDir -Path $module.Path
        $outputDir = Join-Path $moduleRoot $module.Configuration
        if (-not (Test-Path -LiteralPath $outputDir)) {
            $message = "module output not found, skipping: $outputDir"
            if ($module.Required) { throw $message }
            Write-Warn $message
            continue
        }

        $dlls = @(Get-ChildItem -LiteralPath $outputDir -File -Filter '*.dll' -ErrorAction SilentlyContinue)
        if ($dlls.Count -eq 0) {
            $message = "module has no DLLs in $outputDir"
            if ($module.Required) { throw $message }
            Write-Warn $message
            continue
        }
        if ($module.Destination -and $dlls.Count -gt 1) {
            throw "Module '$($module.Path)' has $($dlls.Count) DLLs, so its single 'destination' is ambiguous; use dllOverrides instead."
        }

        foreach ($dll in $dlls) {
            if ($module.Destination) {
                $dest = Normalize-DllDestination $module.Destination
            }
            else {
                $dest = Join-Path (Get-DefaultDllDestination $dll.Name) $dll.Name
                $dest = Normalize-DllDestination $dest
            }
            $candidates[$dest] = $dll.FullName
            Write-Status ("module DLL: $($dll.Name) -> $dest")
        }
    }

    if ($null -ne $script:ConfigObject -and $null -ne $script:ConfigObject.PSObject.Properties['dllOverrides']) {
        $overrides = $script:ConfigObject.dllOverrides
        if ($null -ne $overrides) {
            foreach ($property in $overrides.PSObject.Properties) {
                $dest = $property.Name.Replace('/', '\')
                if ($dest -notmatch '\\') {
                    $dest = Join-Path (Get-DefaultDllDestination $dest) $dest
                }
                $dest = Normalize-DllDestination $dest
                $source = Resolve-PathFrom -Base $script:ModuleDir -Path ([string]$property.Value)
                if (-not (Test-Path -LiteralPath $source)) {
                    throw "dllOverrides source does not exist: $source"
                }
                $candidates[$dest] = $source
                Write-Status ("override DLL: $dest <- $source")
            }
        }
    }

    return $candidates
}

# ---------------------------------------------------------------------------
# Layout construction.
# ---------------------------------------------------------------------------
function Build-RetailBaseline {
    $rootJunctions = @(
        'config',
        'hl2',
        'left4dead2_dlc1',
        'left4dead2_dlc2',
        'left4dead2_dlc3',
        'mods',
        'platform',
        'reshade-shaders',
        'sdk_content',
        'sdk_tools',
        'update'
    )
    $gameJunctions = @(
        'addons',
        'addons_back',
        'ems',
        'expressions',
        'gfx',
        'maps',
        'media',
        'models',
        'neko',
        'reslists',
        'resource',
        'scenes',
        'scripts',
        'shaders',
        'sound'
    )
    $gameRealDirs = @('bin', 'cfg', 'save', 'screenshots', 'downloads', 'materials')

    $rootBin = Join-Path $script:SandboxDir 'bin'
    $gameRoot = Join-Path $script:SandboxDir 'left4dead2'
    $gameBin = Join-Path $gameRoot 'bin'
    $retailGame = Join-Path $script:RetailDir 'left4dead2'

    Ensure-RealDir $rootBin
    Ensure-RealDir $gameRoot
    Ensure-RealDir (Join-Path $script:SandboxDir 'crash_dumps')

    foreach ($name in $rootJunctions) {
        $target = Join-Path $script:RetailDir $name
        if (-not (Test-Path -LiteralPath $target)) {
            Write-Warn "retail directory not found, skipping junction: $target"
            continue
        }
        Ensure-Junction -Link (Join-Path $script:SandboxDir $name) -Target $target
    }

    foreach ($name in $gameRealDirs) {
        Ensure-RealDir (Join-Path $gameRoot $name)
    }
    foreach ($name in $gameJunctions) {
        $target = Join-Path $retailGame $name
        if (-not (Test-Path -LiteralPath $target)) {
            Write-Warn "retail directory not found, skipping junction: $target"
            continue
        }
        Ensure-Junction -Link (Join-Path $gameRoot $name) -Target $target
    }

    # Retail executable + support files at the root.
    foreach ($name in @('left4dead2.exe', 'left4dead2.ico', 'd3d9.dll', 'steam_appid.txt')) {
        $source = Join-Path $script:RetailDir $name
        if (Test-Path -LiteralPath $source) {
            $null = Copy-RetailFileIfMissing -Source $source -Destination (Join-Path $script:SandboxDir $name)
        }
    }

    # Root non-VPK files (gameinfo.txt, steam.inf, caches, local config files).
    # Large read-only VPKs are not under the root today, but handle them anyway.
    foreach ($file in @(Get-ChildItem -LiteralPath $script:RetailDir -File -Force)) {
        if ($file.Name -ieq 'left4dead2.exe' -or $file.Name -ieq 'left4dead2.ico' -or
            $file.Name -ieq 'd3d9.dll' -or $file.Name -ieq 'steam_appid.txt') {
            continue
        }
        if ($file.Name -like '*.vpk') {
            Ensure-AssetFile -Link (Join-Path $script:SandboxDir $file.Name) -Target $file.FullName
            continue
        }
        $skip = $false
        foreach ($pattern in $script:RootFileSkipPatterns) {
            if ($file.Name -like $pattern) { $skip = $true; break }
        }
        if ($skip) { continue }
        $null = Copy-RetailFileIfMissing -Source $file.FullName -Destination (Join-Path $script:SandboxDir $file.Name)
    }

    # Game-root files: VPKs become file links, small files are copied.
    foreach ($file in @(Get-ChildItem -LiteralPath $retailGame -File -Force)) {
        if ($file.Name -like '*.vpk') {
            Ensure-AssetFile -Link (Join-Path $gameRoot $file.Name) -Target $file.FullName
            continue
        }
        $skip = $false
        foreach ($pattern in $script:RootFileSkipPatterns) {
            if ($file.Name -like $pattern) { $skip = $true; break }
        }
        if ($skip) { continue }
        $null = Copy-RetailFileIfMissing -Source $file.FullName -Destination (Join-Path $gameRoot $file.Name)
    }

    # console.log must be a local, writable file even if a previous sandbox had
    # a link there. -condebug writes to it relative to the game directory.
    Ensure-LocalFile -Path (Join-Path $gameRoot 'console.log')

    # Retail bin baseline (overlaid with self-built DLLs later).
    Invoke-Robocopy -Source (Join-Path $script:RetailDir 'bin') -Destination $rootBin -NoNewer
    Invoke-Robocopy -Source (Join-Path $retailGame 'bin') -Destination $gameBin -ExcludeFiles @('*.idb') -NoNewer

    # Writable data: copy once, then keep local changes older-than-retail rule.
    Invoke-Robocopy -Source (Join-Path $retailGame 'cfg') -Destination (Join-Path $gameRoot 'cfg') -NoNewer
    Invoke-Robocopy -Source (Join-Path $retailGame 'save') -Destination (Join-Path $gameRoot 'save') -NoNewer
    Invoke-Robocopy -Source (Join-Path $retailGame 'downloads') -Destination (Join-Path $gameRoot 'downloads') -NoNewer
    Invoke-Robocopy -Source (Join-Path $retailGame 'materials') -Destination (Join-Path $gameRoot 'materials') -NoNewer
}

function Push-SelfBuiltDlls {
    param([Parameter(Mandatory = $true)]$Candidates)
    foreach ($dest in $Candidates.Keys) {
        $source = $Candidates[$dest]
        $target = Join-Path $script:SandboxDir $dest
        $target = Assert-SandboxEntry $target
        $parent = Split-Path -Parent $target
        if (-not (Test-Path -LiteralPath $parent)) {
            $null = New-Item -ItemType Directory -Path $parent -Force
        }
        Copy-Item -LiteralPath $source -Destination $target -Force
        $script:SelfBuilt[$target] = $source
        Write-Status ("self-built overlay: $dest <- $source")
    }
}

function Push-SelfBuiltPdbs {
    param([Parameter(Mandatory = $true)]$Candidates)
    # Build a repo-wide PDB index once: selfbin/artifact drops do not keep PDBs
    # beside the DLL, so fall back to the newest match anywhere in the tree.
    $index = @{}
    foreach ($file in @(Get-ChildItem -LiteralPath $script:RepoRoot -Recurse -File -Filter '*.pdb' -ErrorAction SilentlyContinue)) {
        if (Test-PathUnder -Path $file.FullName -Parent $script:SandboxDir) { continue }
        $key = $file.Name.ToLowerInvariant()
        if (-not $index.ContainsKey($key) -or $index[$key].LastWriteTimeUtc -lt $file.LastWriteTimeUtc) {
            $index[$key] = $file
        }
    }
    $copied = 0
    foreach ($dest in $Candidates.Keys) {
        $source = $Candidates[$dest]
        $sourceDir = Split-Path -Parent $source
        $pdbName = [System.IO.Path]::GetFileNameWithoutExtension($source) + '.pdb'
        $pdb = Join-Path $sourceDir $pdbName
        if (-not (Test-Path -LiteralPath $pdb)) {
            if ($index.ContainsKey($pdbName.ToLowerInvariant())) {
                $pdb = $index[$pdbName.ToLowerInvariant()].FullName
            }
            else { continue }
        }
        # Symbols live next to the DLLs they describe: <dll dir>\symbols\<name>.pdb.
        $symbolDir = Join-Path $script:SandboxDir (Join-Path (Split-Path -Parent $dest) 'symbols')
        $symbolDir = Assert-SandboxEntry $symbolDir
        if (-not (Test-Path -LiteralPath $symbolDir)) {
            $null = New-Item -ItemType Directory -Path $symbolDir -Force
        }
        Copy-Item -LiteralPath $pdb -Destination (Join-Path $symbolDir $pdbName) -Force
        $copied++
    }
    Write-Status "symbols   : $copied PDB(s) staged for dbghelp"
}

# ---------------------------------------------------------------------------
# Manifest.
# ---------------------------------------------------------------------------
function Get-FileSha256 {
    param([Parameter(Mandatory = $true)][string]$Path)
    try {
        return (Get-FileHash -LiteralPath $Path -Algorithm SHA256 -ErrorAction Stop).Hash.ToLowerInvariant()
    }
    catch {
        return $null
    }
}

function New-Manifest {
    $junctions = @()
    foreach ($key in @($script:JunctionTargets.Keys | Sort-Object)) {
        $junctions += [ordered]@{
            path   = Get-SandboxRelative $key
            target = $script:JunctionTargets[$key]
        }
    }

    $assetLinks = @()
    foreach ($key in @($script:AssetModes.Keys | Sort-Object)) {
        $assetLinks += [ordered]@{
            path   = Get-SandboxRelative $key
            mode   = $script:AssetModes[$key]
            target = $script:AssetTargets[$key]
        }
    }

    $realDirs = @()
    foreach ($key in @($script:RealDirs | Sort-Object)) {
        $realDirs += Get-SandboxRelative $key
    }

    $dlls = @()
    foreach ($relDir in @('bin', 'left4dead2\bin')) {
        $dir = Join-Path $script:SandboxDir $relDir
        if (-not (Test-Path -LiteralPath $dir)) { continue }
        foreach ($file in @(Get-ChildItem -LiteralPath $dir -File -Filter '*.dll' | Sort-Object Name)) {
            $full = $file.FullName
            $relative = Get-SandboxRelative $full
            $isSelfBuilt = $script:SelfBuilt.ContainsKey($full)
            $record = [ordered]@{
                path             = $relative
                source           = $(if ($isSelfBuilt) { 'self-built' } else { 'retail-fallback' })
                size             = $file.Length
                lastWriteTimeUtc = $file.LastWriteTimeUtc.ToString('o')
                sha256           = Get-FileSha256 $full
            }
            if ($isSelfBuilt) {
                $record['sourcePath'] = $script:SelfBuilt[$full]
                $record['moduleOutput'] = $true
            }
            else {
                $record['retailPath'] = Join-Path $script:RetailDir $relative.Replace('/', '\')
            }
            $dlls += $record
        }
    }

    $selfBuiltCount = @($dlls | Where-Object { $_.source -eq 'self-built' }).Count
    $retailCount = @($dlls | Where-Object { $_.source -eq 'retail-fallback' }).Count

    $manifest = [ordered]@{
        schemaVersion    = 1
        generatedAt      = (Get-Date).ToString('o')
        retailDir        = $script:RetailDir
        sandboxDir       = $script:SandboxDir
        moduleDir        = $script:ModuleDir
        assetLinkMode    = $script:AssetLink
        junctions        = $junctions
        assetLinks       = $assetLinks
        realDirectories  = $realDirs
        dlls             = $dlls
        dllSummary       = [ordered]@{
            total          = $dlls.Count
            selfBuilt      = $selfBuiltCount
            retailFallback = $retailCount
        }
        launch           = [ordered]@{
            args             = @($script:LaunchArgs)
            commandLine      = $null
            pid              = $null
            startedAt        = $null
            workingDirectory = $script:SandboxDir
        }
    }
    return $manifest
}

function Write-Manifest {
    param([Parameter(Mandatory = $true)]$Manifest)
    $json = $Manifest | ConvertTo-Json -Depth 10
    $path = Join-Path $script:SandboxDir 'sandbox_manifest.json'
    [System.IO.File]::WriteAllText($path, $json, [System.Text.UTF8Encoding]::new($false))
    return $path
}

# ---------------------------------------------------------------------------
# Main.
# ---------------------------------------------------------------------------
try {
    $script:ConfigObject = Read-Config

    # Resolve paths: explicit parameter wins over config; config-relative paths
    # are based at the repository root.
    $retailFromConfig = $false
    if (-not $PSBoundParameters.ContainsKey('RetailDir')) {
        if ($null -ne $script:ConfigObject -and $null -ne $script:ConfigObject.PSObject.Properties['retailDir'] -and $script:ConfigObject.retailDir) {
            $RetailDir = [string]$script:ConfigObject.retailDir
            $retailFromConfig = $true
        }
    }
    if ([string]::IsNullOrWhiteSpace($RetailDir)) {
        throw 'RetailDir is required: pass -RetailDir or set "retailDir" in build\sandbox.json.'
    }
    $retailBase = $(if ($retailFromConfig) { $script:RepoRoot } else { (Get-Location).Path })
    $script:RetailDir = Normalize-Directory (Resolve-PathFrom -Base $retailBase -Path $RetailDir)
    if (-not (Test-Path -LiteralPath $script:RetailDir)) {
        throw "RetailDir does not exist: $($script:RetailDir)"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $script:RetailDir 'left4dead2.exe'))) {
        throw "RetailDir does not look like a Left 4 Dead 2 install (left4dead2.exe missing): $($script:RetailDir)"
    }

    $sandboxFromConfig = $false
    if (-not $PSBoundParameters.ContainsKey('SandboxDir')) {
        if ($null -ne $script:ConfigObject -and $null -ne $script:ConfigObject.PSObject.Properties['sandboxDir'] -and $script:ConfigObject.sandboxDir) {
            $SandboxDir = [string]$script:ConfigObject.sandboxDir
            $sandboxFromConfig = $true
        }
    }
    $sandboxBase = $(if ($sandboxFromConfig) { $script:RepoRoot } else { (Get-Location).Path })
    $script:SandboxDir = Normalize-Directory (Resolve-PathFrom -Base $sandboxBase -Path $SandboxDir)

    if (Test-SameOrUnder -Path $script:SandboxDir -Parent $script:RetailDir) {
        throw "SandboxDir is inside RetailDir. Refusing to modify the retail install: $($script:SandboxDir)"
    }
    if (Test-SameOrUnder -Path $script:RetailDir -Parent $script:SandboxDir) {
        throw "RetailDir is inside SandboxDir. Refusing to build a sandbox that contains the retail install: $($script:RetailDir)"
    }
    if ($script:SandboxDir.Equals($script:RetailDir, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "SandboxDir and RetailDir are the same directory: $($script:SandboxDir)"
    }

    if (-not $PSBoundParameters.ContainsKey('ModuleDir')) {
        if ($null -ne $script:ConfigObject -and $null -ne $script:ConfigObject.PSObject.Properties['moduleDir'] -and $script:ConfigObject.moduleDir) {
            $ModuleDir = [string]$script:ConfigObject.moduleDir
        }
    }
    $script:ModuleDir = Normalize-Directory (Resolve-PathFrom -Base $script:RepoRoot -Path $ModuleDir)

    if ($null -ne $script:ConfigObject -and $null -ne $script:ConfigObject.PSObject.Properties['assetLink'] -and $script:ConfigObject.assetLink) {
        $script:AssetLink = ([string]$script:ConfigObject.assetLink).ToLowerInvariant()
    }
    if ($script:AssetLink -notin @('auto', 'symlink', 'hardlink', 'copy')) {
        throw "assetLink must be one of auto, symlink, hardlink, copy (got '$($script:AssetLink)')."
    }

    # Launch args: config extraArgs, always including -game left4dead2.
    if ($null -ne $script:ConfigObject -and $null -ne $script:ConfigObject.PSObject.Properties['extraArgs'] -and $null -ne $script:ConfigObject.extraArgs) {
        foreach ($arg in @($script:ConfigObject.extraArgs)) {
            if ($null -ne $arg) { $script:LaunchArgs.Add([string]$arg) }
        }
    }
    if ($script:LaunchArgs.Count -eq 0) {
        foreach ($arg in @('-insecure', '-novid', '-windowed', '-console', '-condebug')) {
            $script:LaunchArgs.Add($arg)
        }
    }
    $hasGameArg = $false
    foreach ($arg in $script:LaunchArgs) {
        if ($arg -ieq '-game') { $hasGameArg = $true; break }
    }
    if (-not $hasGameArg) {
        $script:LaunchArgs.Insert(0, 'left4dead2')
        $script:LaunchArgs.Insert(0, '-game')
    }

    Write-Status "repo        : $($script:RepoRoot)"
    Write-Status "retail      : $($script:RetailDir)"
    Write-Status "sandbox     : $($script:SandboxDir)"
    Write-Status "module root : $($script:ModuleDir)"
    Write-Status "asset link  : $($script:AssetLink)"

    # Refuse to update a sandbox while its game is running.
    foreach ($process in @(Get-Process -Name left4dead2 -ErrorAction SilentlyContinue)) {
        $processPath = $null
        try { $processPath = $process.Path } catch { }
        if ($processPath -and (Test-PathUnder -Path $processPath -Parent $script:SandboxDir)) {
            throw "The sandbox game is already running (PID $($process.Id)). Close it before rebuilding/updating the sandbox."
        }
        if ($processPath -and (Test-PathUnder -Path $processPath -Parent $script:RetailDir)) {
            Write-Warn "The retail game is running (PID $($process.Id)); the sandbox may conflict through the hl2_singleton_mutex."
        }
    }

    $sandboxExisted = Test-Path -LiteralPath $script:SandboxDir
    $createdSandbox = $false
    if (-not $sandboxExisted) {
        $null = New-Item -ItemType Directory -Path $script:SandboxDir -Force
        $createdSandbox = $true
    }
    else {
        $existingEntries = @(Get-ChildItem -LiteralPath $script:SandboxDir -Force)
        if ($existingEntries.Count -eq 0) { $createdSandbox = $true }
    }

    $markerPath = Join-Path $script:SandboxDir '.l4d2-sandbox-marker.json'
    $hasMarker = Test-Path -LiteralPath $markerPath
    if ($createdSandbox -or $hasMarker) {
        $marker = [ordered]@{
            tool      = 'build/run_sandbox.ps1'
            retailDir = $script:RetailDir
            createdAt = $(if ($hasMarker) {
                try { (Get-Content -LiteralPath $markerPath -Raw -Encoding UTF8 | ConvertFrom-Json).createdAt } catch { (Get-Date).ToString('o') }
            } else { (Get-Date).ToString('o') })
            updatedAt = (Get-Date).ToString('o')
        }
        [System.IO.File]::WriteAllText($markerPath, ($marker | ConvertTo-Json), [System.Text.UTF8Encoding]::new($false))
        $hasMarker = $true
    }

    if ($Rebuild) {
        if (-not (Test-Path -LiteralPath $markerPath)) {
            $safeEntries = @(Get-ChildItem -LiteralPath $script:SandboxDir -Force | Where-Object { $_.Name -ine '.l4d2-sandbox-marker.json' })
            if ($safeEntries.Count -gt 0) {
                throw "Refusing -Rebuild: '$($script:SandboxDir)' is not empty and has no .l4d2-sandbox-marker.json. " +
                    'Delete it manually if it is a stale sandbox.'
            }
        }
        Write-Status 'rebuilding sandbox layout'
        Reset-Sandbox
    }

    # File-link capability is checked before building the layout so we do not
    # leave a half-built sandbox when symlinks are unavailable.
    if ($script:AssetLink -eq 'symlink' -or ($script:AssetLink -eq 'auto' -and -not (Test-SameVolume -Left $script:SandboxDir -Right $script:RetailDir))) {
        if (-not (Test-SymlinkCapability)) {
            if ($script:AllowAssetCopy -and $script:AssetLink -eq 'auto') {
                Write-Warn 'file symlinks are unavailable; falling back to copying large assets (-AllowAssetCopy)'
                $script:AssetLink = 'copy'
            }
            else {
                throw ('File symlinks are not permitted on this machine. Enable Windows Developer Mode ' +
                    'or run elevated, or pass -AllowAssetCopy to copy the VPKs (roughly 13.7 GB).')
            }
        }
    }

    $moduleCandidates = Get-ModuleCandidates

    Build-RetailBaseline
    Push-SelfBuiltDlls -Candidates $moduleCandidates
    Push-SelfBuiltPdbs -Candidates $moduleCandidates

    $manifest = New-Manifest
    $manifestPath = Write-Manifest -Manifest $manifest

    Write-Status ("junctions: {0}; file links: {1}; real dirs: {2}" -f $script:JunctionTargets.Count, $script:AssetModes.Count, $script:RealDirs.Count)
    Write-Status ("DLLs: {0} total, {1} self-built, {2} retail" -f $manifest.dllSummary.total, $manifest.dllSummary.selfBuilt, $manifest.dllSummary.retailFallback)
    Write-Status "manifest : $manifestPath"

    $launchedProcess = $null
    if (-not $NoLaunch) {
        if (-not (Get-Process -Name steam -ErrorAction SilentlyContinue)) {
            throw 'Steam is not running. Start Steam and sign in first; the game needs SteamAPI_Init even in a sandbox.'
        }

        $exe = Join-Path $script:SandboxDir 'left4dead2.exe'
        if (-not (Test-Path -LiteralPath $exe)) {
            throw "Sandbox executable missing: $exe"
        }
        $argLine = (@($script:LaunchArgs) | ForEach-Object {
            if ($_ -match '\s') { '"' + $_ + '"' } else { $_ }
        }) -join ' '
        $manifest.launch.commandLine = ('"' + $exe + '" ' + $argLine)

        Write-Status ("launching: $exe $argLine")
        $launchedProcess = Start-Process -FilePath $exe -ArgumentList $argLine -WorkingDirectory $script:SandboxDir -PassThru
        $manifest.launch.pid = $launchedProcess.Id
        $manifest.launch.startedAt = (Get-Date).ToString('o')
        $null = Write-Manifest -Manifest $manifest

        Start-Sleep -Seconds 1
        $launchedProcess.Refresh()
        if ($launchedProcess.HasExited) {
            $consoleLog = Join-Path $script:SandboxDir 'left4dead2\console.log'
            if (Test-Path -LiteralPath $consoleLog) {
                Write-Host '--- console.log (tail) ---'
                Get-Content -LiteralPath $consoleLog -Tail 20 | ForEach-Object { Write-Host $_ }
                Write-Host '--- end console.log ---'
            }
            throw "The game exited during the first second (exit code $($launchedProcess.ExitCode)). See $consoleLog"
        }
        Write-Status ("game is running: PID {0}" -f $launchedProcess.Id)
    }
    else {
        Write-Status 'launch skipped (-NoLaunch)'
    }

    if ($PassThru) {
        [pscustomobject]@{
            SandboxDir   = $script:SandboxDir
            ManifestPath = $manifestPath
            Manifest     = $manifest
            Process      = $launchedProcess
        }
    }
}
catch {
    Write-Host ''
    Write-Host ('ERROR: ' + $_.Exception.Message) -ForegroundColor Red
    if ($_.ScriptStackTrace) {
        Write-Host $_.ScriptStackTrace -ForegroundColor DarkGray
    }
    exit 1
}
