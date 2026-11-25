[CmdletBinding()]
param(
    [string]$OutputPath = "",

    [switch]$SkipAppBuild
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$HostBuildDirectory = Join-Path $ProjectRoot 'build\emulator-host-release'
$OutputsDirectory = Join-Path $ProjectRoot 'outputs'
$StageRoot = Join-Path $OutputsDirectory 'PicoOS Emulator'
$ArchivePath = if ($OutputPath) {
    [IO.Path]::GetFullPath((Join-Path $ProjectRoot $OutputPath))
} else {
    Join-Path $OutputsDirectory 'PicoOS Emulator.zip'
}
. (Join-Path $PSScriptRoot 'visual-studio.ps1')

$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot
Import-CalcVisualStudioEnvironment $VisualStudioRoot

& $CMake `
    -S $ProjectRoot `
    -B $HostBuildDirectory `
    -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$Ninja" `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded `
    -DCALC_BUILD_TESTS=OFF
if ($LASTEXITCODE -ne 0) { throw "Portable emulator configure failed with exit code $LASTEXITCODE." }

& $CMake --build $HostBuildDirectory
if ($LASTEXITCODE -ne 0) { throw "Portable emulator build failed with exit code $LASTEXITCODE." }

if (-not $SkipAppBuild) {
    & (Join-Path $PSScriptRoot 'apps.ps1') all -Configuration Release
    if ($LASTEXITCODE -ne 0) { throw "App package build failed with exit code $LASTEXITCODE." }
}

$ResolvedOutputs = [IO.Path]::GetFullPath($OutputsDirectory)
foreach ($Target in @($StageRoot, $ArchivePath)) {
    $ResolvedTarget = [IO.Path]::GetFullPath($Target)
    if (-not $ResolvedTarget.StartsWith(
            $ResolvedOutputs + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to replace an emulator artifact outside outputs: $ResolvedTarget"
    }
    if (Test-Path -LiteralPath $ResolvedTarget) {
        Remove-Item -LiteralPath $ResolvedTarget -Recurse -Force
    }
}

$Resources = Join-Path $StageRoot 'resources'
$Modules = Join-Path $Resources 'modules'
$Packages = Join-Path $Resources 'packages'
New-Item -ItemType Directory -Path $Modules, $Packages -Force | Out-Null

Copy-Item -LiteralPath (Join-Path $HostBuildDirectory 'simulator\picoos-sim.exe') `
    -Destination (Join-Path $StageRoot 'PicoOS Emulator.exe')
Copy-Item -LiteralPath (Join-Path $HostBuildDirectory 'apps\picoos-modules.tsv') `
    -Destination (Join-Path $Modules 'picoos-modules.tsv')

$AppDirectories = @(Get-ChildItem -LiteralPath (Join-Path $ProjectRoot 'apps') -Directory |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'app.toml') } |
    Sort-Object Name)
foreach ($AppDirectory in $AppDirectories) {
    $Slug = $AppDirectory.Name
    $ModuleSource = Join-Path $HostBuildDirectory ("apps\{0}\picoos-{0}.dll" -f $Slug)
    $PackageSource = Join-Path $ProjectRoot ("build\apps-pico2w\packages\{0}.capp" -f $Slug)
    if (-not (Test-Path -LiteralPath $ModuleSource)) {
        throw "Missing Windows app module: $ModuleSource"
    }
    if (-not (Test-Path -LiteralPath $PackageSource)) {
        throw "Missing launcher catalog package: $PackageSource"
    }
    $ModuleDestination = Join-Path $Modules $Slug
    New-Item -ItemType Directory -Path $ModuleDestination -Force | Out-Null
    Copy-Item -LiteralPath $ModuleSource -Destination $ModuleDestination
    Copy-Item -LiteralPath $PackageSource -Destination $Packages
}

$Launcher = @'
@echo off
cd /d "%~dp0"
start "" "%~dp0PicoOS Emulator.exe" --apps "%~dp0resources\packages" --modules "%~dp0resources\modules" --data-root "%~dp0data" --export-root "%~dp0network-share"
'@
Set-Content -LiteralPath (Join-Path $StageRoot 'Launch PicoOS.cmd') `
    -Value $Launcher -Encoding Ascii

$Readme = @'
PicoOS Emulator - Windows Showcase
==================================

Double-click "Launch PicoOS.cmd".

Controls
--------
Arrow keys       Move around
Enter            Open/select
Space            Type a space in text controls
Escape          Go back or cancel a screen
Backspace       Delete editable text; never navigate
Tab              Change controls in supported apps
F5               Open/close resident Settings from home
Settings / Wi-Fi Edit eight saved profiles (emulator uses Windows networking)
F10              Exit the current app safely
Other F-keys     PicoCalc function keys

App data is saved inside the "data" folder. Simulated network exports are
written beneath "network-share". Delete either folder while the emulator is
closed if you want to reset it.

This showcase contains Windows x64 builds only. It contains no PicoOS firmware,
UF2 files, source code, compilers, or development tools. The internal .capp
files under resources/packages supply launcher names, versions, IDs, and icons;
their RP2350 instructions are validated as package data but never executed by
Windows. Matching native Windows DLLs live under resources/modules.
'@
Set-Content -LiteralPath (Join-Path $StageRoot 'README.txt') `
    -Value $Readme -Encoding UTF8
. (Join-Path $PSScriptRoot 'ssh-notices.ps1')
Copy-SshNotices -ProjectRoot $ProjectRoot -Destination (Join-Path $StageRoot 'licenses')
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'apps/calculator/licenses/newlib.txt') `
    -Destination (Join-Path $StageRoot 'licenses/newlib.txt')

$FilesToHash = @(Get-ChildItem -LiteralPath $StageRoot -File -Recurse | Sort-Object FullName)
$HashLines = foreach ($File in $FilesToHash) {
    $Relative = [IO.Path]::GetRelativePath($StageRoot, $File.FullName).Replace('\', '/')
    $Hash = (Get-FileHash -LiteralPath $File.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$Hash  $Relative"
}
Set-Content -LiteralPath (Join-Path $StageRoot 'SHA256SUMS.txt') `
    -Value $HashLines -Encoding Ascii

Compress-Archive -LiteralPath $StageRoot -DestinationPath $ArchivePath -CompressionLevel Optimal
$ArchiveHash = (Get-FileHash -LiteralPath $ArchivePath -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Output "PicoOS Emulator bundle: $ArchivePath"
Write-Output "Applications: $($AppDirectories.Count)"
Write-Output "SHA-256: $ArchiveHash"
