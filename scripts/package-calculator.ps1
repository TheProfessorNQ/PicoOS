[CmdletBinding()]
param([switch]$SkipBuild)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'apps.ps1') all -Configuration Release
    if ($LASTEXITCODE -ne 0) { throw 'Calculator package build failed.' }
}
$Manifest = Get-Content -LiteralPath (Join-Path $ProjectRoot 'apps/calculator/app.toml') -Raw
$VersionMatch = [regex]::Match($Manifest, '(?m)^version = "([0-9]+\.[0-9]+\.[0-9]+)"')
if (-not $VersionMatch.Success) { throw 'Calculator version is missing or invalid.' }
$Version = $VersionMatch.Groups[1].Value
$BuildRoot = [IO.Path]::GetFullPath((Join-Path $ProjectRoot 'build'))
$StageRoot = [IO.Path]::GetFullPath((Join-Path $BuildRoot 'calculator-release'))
if (-not $StageRoot.StartsWith($BuildRoot + [IO.Path]::DirectorySeparatorChar,
        [StringComparison]::OrdinalIgnoreCase)) { throw 'Invalid calculator staging path.' }
if (Test-Path -LiteralPath $StageRoot) { Remove-Item -LiteralPath $StageRoot -Recurse -Force }
$Docs = Join-Path $StageRoot 'docs'
$Notices = Join-Path $StageRoot 'licenses'
New-Item -ItemType Directory -Path $Docs, $Notices -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $BuildRoot 'apps-pico2w/packages/calculator.capp') -Destination $StageRoot
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'apps/calculator/licenses/newlib.txt') -Destination $Notices
$Guide = Get-Content -LiteralPath (Join-Path $ProjectRoot 'apps/calculator/README.md') -Raw
$Guide = $Guide.Replace('../../docs/', '').Replace('../../proofs/', '')
Set-Content -LiteralPath (Join-Path $Docs 'USER_GUIDE.md') -Value $Guide -Encoding utf8
foreach ($Name in @('CALCULATOR_GRAPHING.md','CALCULATOR_VARIABLES.md')) {
    Copy-Item -LiteralPath (Join-Path $ProjectRoot "docs/$Name") -Destination $Docs
}
foreach ($Name in @('CALCULATOR_OVERHAUL_2026-11-14.md','CALCULATOR_REVIEW_2026-11-14.md')) {
    Copy-Item -LiteralPath (Join-Path $ProjectRoot "proofs/$Name") -Destination $Docs
}
$Readme = @"
Calculator $Version for PicoOS

Copy calculator.capp to the SD card's apps/PicoOS directory, replacing the
previous Calculator package. Keep the licenses directory with redistributed
copies. Use a current PicoOS build; this package runs on either supported
compute module and does not require PSRAM. It is an application, not a UF2.

For a Windows preview, use the separate PicoOS Emulator distribution.
See docs/USER_GUIDE.md for controls, functions, limits, and recovery.

Old variable formats are preserved, not automatically converted. If Home
reports an incompatible store, F9 twice makes a recovery backup before
creating a new store. Never delete the old file just to dismiss the message.

Host/device cross-build verification is complete. Integrated PicoCalc hardware
validation remains pending for both supported modules.
"@
Set-Content -LiteralPath (Join-Path $StageRoot 'README.txt') -Value $Readme -Encoding utf8
$Hashes = Get-ChildItem -LiteralPath $StageRoot -File -Recurse | Sort-Object FullName | ForEach-Object {
    $Relative = [IO.Path]::GetRelativePath($StageRoot, $_.FullName).Replace('\', '/')
    "{0}  {1}" -f (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant(), $Relative
}
Set-Content -LiteralPath (Join-Path $StageRoot 'SHA256SUMS.txt') -Value $Hashes -Encoding ascii
$Archive = Join-Path $ProjectRoot "outputs/Calculator $Version.zip"
Compress-Archive -Path (Join-Path $StageRoot '*') -DestinationPath $Archive -CompressionLevel Optimal -Force
Write-Output "Calculator release: $Archive"
Get-FileHash -LiteralPath $Archive -Algorithm SHA256
