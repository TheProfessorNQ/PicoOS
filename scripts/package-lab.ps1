[CmdletBinding()]
param(
    [string]$OutputPath = '',
    [string]$BuildPath = ''
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$BuildDirectory = if ($BuildPath) {
    [IO.Path]::GetFullPath((Join-Path $ProjectRoot $BuildPath))
} else {
    Join-Path $ProjectRoot 'build\lab-tester-release'
}
$BuildRoot = [IO.Path]::GetFullPath((Join-Path $ProjectRoot 'build'))
if (-not $BuildDirectory.StartsWith(
        $BuildRoot + [IO.Path]::DirectorySeparatorChar,
        [StringComparison]::OrdinalIgnoreCase)) {
    throw "Refusing to use a lab build directory outside build: $BuildDirectory"
}
$OutputsDirectory = Join-Path $ProjectRoot 'outputs'
$StageRoot = Join-Path $OutputsDirectory 'PicoOS Lab Kit'
$PreservedLogs = Join-Path $ProjectRoot (
    'build\lab-preserved-results-{0}' -f [Guid]::NewGuid().ToString('N'))
$ArchivePath = if ($OutputPath) {
    [IO.Path]::GetFullPath((Join-Path $ProjectRoot $OutputPath))
} else {
    Join-Path $OutputsDirectory 'PicoOS Lab Kit.zip'
}
. (Join-Path $PSScriptRoot 'visual-studio.ps1')

$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot
Import-CalcVisualStudioEnvironment $VisualStudioRoot

& $CMake `
    -S $ProjectRoot `
    -B $BuildDirectory `
    -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$Ninja" `
    -DCMAKE_BUILD_TYPE=Release `
    -DCALC_BUILD_HOST_TOOLS=ON `
    -DCALC_BUILD_TESTS=OFF `
    -DCALC_BUILD_REFERENCE_APPS=OFF `
    -DCALC_BUILD_SIMULATOR=OFF
if ($LASTEXITCODE -ne 0) { throw "Lab tester configure failed with exit code $LASTEXITCODE." }

& $CMake --build $BuildDirectory --target picoos-lab-tester
if ($LASTEXITCODE -ne 0) { throw "Lab tester build failed with exit code $LASTEXITCODE." }

& (Join-Path $PSScriptRoot 'lab-firmware.ps1') all -Configuration Release
if ($LASTEXITCODE -ne 0) { throw "Lab firmware build failed with exit code $LASTEXITCODE." }

New-Item -ItemType Directory -Path $OutputsDirectory -Force | Out-Null
$LogsToPreserve = @()
if (Test-Path -LiteralPath $StageRoot) {
    $LogsToPreserve = @(Get-ChildItem -LiteralPath $StageRoot -File `
        -Filter 'picoos-lab-*.txt' -ErrorAction SilentlyContinue)
    if ($LogsToPreserve.Count -ne 0) {
        New-Item -ItemType Directory -Path $PreservedLogs -Force | Out-Null
        foreach ($Log in $LogsToPreserve) {
            Copy-Item -LiteralPath $Log.FullName -Destination $PreservedLogs
        }
    }
}
$ResolvedOutputs = [IO.Path]::GetFullPath($OutputsDirectory)
foreach ($Target in @($StageRoot, $ArchivePath)) {
    $ResolvedTarget = [IO.Path]::GetFullPath($Target)
    if (-not $ResolvedTarget.StartsWith(
            $ResolvedOutputs + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to replace a lab artifact outside outputs: $ResolvedTarget"
    }
    if (Test-Path -LiteralPath $ResolvedTarget) {
        Remove-Item -LiteralPath $ResolvedTarget -Recurse -Force
    }
}
New-Item -ItemType Directory -Path $StageRoot -Force | Out-Null

$TesterSource = Join-Path $BuildDirectory 'tools\lab-tester\picoos-lab-tester.exe'
$FirmwareSource = Join-Path $ProjectRoot 'build\lab-pico2w\picoos-lab.uf2'
foreach ($Required in @($TesterSource, $FirmwareSource)) {
    if (-not (Test-Path -LiteralPath $Required)) {
        throw "Missing lab-kit build product: $Required"
    }
}
Copy-Item -LiteralPath $TesterSource -Destination (Join-Path $StageRoot 'PicoOS Lab Tester.exe')
Copy-Item -LiteralPath $FirmwareSource -Destination (Join-Path $StageRoot 'picoos-lab-pico2w.uf2')
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'docs\PICO2W_LAB.md') `
    -Destination (Join-Path $StageRoot 'TESTING.md')

$Readme = @'
PicoOS Bare Pico 2 W Laboratory
================================

1. Read TESTING.md before flashing anything.
2. Flash picoos-lab-pico2w.uf2 to a standard Raspberry Pi Pico 2 W.
3. Start PicoOS Lab Tester.exe and connect to its USB serial port.
4. Use "Exact validation using this PC" first.
5. A physical-printer route sends one small page to TCP port 9100 only after
   confirmation. Select a language your printer actually supports.
6. The SSH identification route connects to TCP port 22, validates only the
   server's public identification line, then closes without authentication.

This UF2 is laboratory firmware, not the PicoCalc operating-system firmware.
Wi-Fi credentials remain in Pico RAM and are neither displayed nor saved by
the Windows tester. Results are saved beneath LocalAppData\PicoOS Lab\Results.
'@
Set-Content -LiteralPath (Join-Path $StageRoot 'README.txt') -Value $Readme -Encoding UTF8

$FilesToHash = @(Get-ChildItem -LiteralPath $StageRoot -File | Sort-Object Name)
$HashLines = foreach ($File in $FilesToHash) {
    $Hash = (Get-FileHash -LiteralPath $File.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$Hash  $($File.Name)"
}
Set-Content -LiteralPath (Join-Path $StageRoot 'SHA256SUMS.txt') `
    -Value $HashLines -Encoding Ascii

Compress-Archive -LiteralPath $StageRoot -DestinationPath $ArchivePath -CompressionLevel Optimal
$ArchiveHash = (Get-FileHash -LiteralPath $ArchivePath -Algorithm SHA256).Hash.ToLowerInvariant()
if ($LogsToPreserve.Count -ne 0) {
    foreach ($Log in Get-ChildItem -LiteralPath $PreservedLogs -File) {
        Copy-Item -LiteralPath $Log.FullName -Destination $StageRoot
    }
}
Write-Output "PicoOS Lab Kit: $ArchivePath"
Write-Output "SHA-256: $ArchiveHash"
