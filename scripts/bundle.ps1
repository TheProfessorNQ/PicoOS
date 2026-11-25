[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$BuildRoot = Join-Path $ProjectRoot 'build'
$BundleRoot = Join-Path $BuildRoot 'sd-bundle'
$PackageRoot = Join-Path $BuildRoot 'apps-pico2w\packages'
$FirmwareTargets = @(
    @{
        Id = 'pico2w'
        Name = 'Raspberry Pi Pico 2 W'
        Source = Join-Path $BuildRoot 'firmware-pico2w\picoos.uf2'
        Destination = 'picoos-pico2w.uf2'
        FlashBytes = 4MB
        PsramBytes = 0
    }
)
$HostBuild = if ($Configuration -eq 'Release') { 'host-release' } else { 'host-debug' }
$CappPack = Join-Path $BuildRoot "$HostBuild\tools\capp-pack\capp-pack.exe"
$ApiHeader = Get-Content -LiteralPath (Join-Path $ProjectRoot 'sdk\include\calc\api.h') -Raw
$MajorMatch = [regex]::Match($ApiHeader, '#define\s+CALC_ABI_VERSION_MAJOR\s+(\d+)u')
$MinorMatch = [regex]::Match($ApiHeader, '#define\s+CALC_ABI_VERSION_MINOR\s+(\d+)u')
if (-not $MajorMatch.Success -or -not $MinorMatch.Success) {
    throw 'Could not read the Calc ABI version from sdk/include/calc/api.h.'
}
$AbiVersion = "$($MajorMatch.Groups[1].Value).$($MinorMatch.Groups[1].Value)"

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'apps.ps1') all -Configuration $Configuration
    if ($LASTEXITCODE -ne 0) { throw 'Application build failed.' }
    foreach ($FirmwareTarget in $FirmwareTargets) {
        & (Join-Path $PSScriptRoot 'firmware.ps1') -Configuration $Configuration `
            -Target $FirmwareTarget.Id
        if ($LASTEXITCODE -ne 0) {
            throw "Firmware build failed for $($FirmwareTarget.Name)."
        }
    }
}
foreach ($FirmwareTarget in $FirmwareTargets) {
    if (-not (Test-Path -LiteralPath $FirmwareTarget.Source)) {
        throw "Missing firmware for $($FirmwareTarget.Name): $($FirmwareTarget.Source)"
    }
}
if (-not (Test-Path -LiteralPath $CappPack)) { throw "Missing package validator: $CappPack" }

if (Test-Path -LiteralPath $BundleRoot) {
    $ResolvedBundle = (Resolve-Path -LiteralPath $BundleRoot).Path
    $ResolvedBuild = (Resolve-Path -LiteralPath $BuildRoot).Path
    if (-not $ResolvedBundle.StartsWith($ResolvedBuild + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to replace bundle outside build directory: $ResolvedBundle"
    }
    Remove-Item -LiteralPath $ResolvedBundle -Recurse -Force
}

$AppsDestination = Join-Path $BundleRoot 'sdcard\apps\PicoOS'
$ConfigDestination = Join-Path $BundleRoot 'sdcard\picoos'
$SharedDestination = Join-Path $BundleRoot 'sdcard\shared'
$FirmwareDestination = Join-Path $BundleRoot 'firmware'
New-Item -ItemType Directory -Path $AppsDestination, $ConfigDestination, $SharedDestination, $FirmwareDestination | Out-Null
foreach ($FirmwareTarget in $FirmwareTargets) {
    Copy-Item -LiteralPath $FirmwareTarget.Source `
        -Destination (Join-Path $FirmwareDestination $FirmwareTarget.Destination)
}
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'sdcard\picoos\wifi.cfg.example') `
    -Destination (Join-Path $ConfigDestination 'wifi.cfg.example')
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'sdcard\picoos\wired.cfg.example') `
    -Destination (Join-Path $ConfigDestination 'wired.cfg.example')
$ReleaseInfo = @"
PICOOS_RELEASE_V1
firmware=0.1.0
abi=$AbiVersion.0
package=0.4.0
target=picocalc-rp2350
"@
[IO.File]::WriteAllText((Join-Path $ConfigDestination 'release.info'),
    $ReleaseInfo.Replace("`r`n", "`n"), [Text.UTF8Encoding]::new($false))

$AppDirectories = @(Get-ChildItem -LiteralPath (Join-Path $ProjectRoot 'apps') -Directory |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'app.toml') } | Sort-Object Name)
if ($AppDirectories.Count -eq 0) { throw 'No application manifests were discovered.' }
$ExpectedPackageNames = @($AppDirectories | ForEach-Object { "$($_.Name).capp" })
$ActualPackageNames = @(Get-ChildItem -LiteralPath $PackageRoot -Filter '*.capp' -File |
    Sort-Object Name | ForEach-Object { $_.Name })
$Difference = @(Compare-Object -ReferenceObject $ExpectedPackageNames -DifferenceObject $ActualPackageNames)
if ($Difference.Count -ne 0) {
    throw "Package directory does not exactly match app manifests:`n$($Difference | Out-String)"
}
$Ids = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$Packages = @()
$DiagnosticApps = @('accessory-conformance', 'audio', 'ble-data-check', 'buffered-memory', 'c-api', 'controls', 'display-input',
    'files', 'hello', 'lifecycle', 'network-export', 'pdf-maker', 'resource-check', 'settings', 'shared-memory-network', 'time')
$DiagnosticsDestination = Join-Path $AppsDestination 'Diagnostics'
New-Item -ItemType Directory -Path $DiagnosticsDestination | Out-Null
# The paged catalog has no former twelve-app-per-folder limit.
foreach ($AppDirectory in $AppDirectories) {
    $Package = Get-Item -LiteralPath (Join-Path $PackageRoot "$($AppDirectory.Name).capp")
    & $CappPack validate $Package.FullName
    if ($LASTEXITCODE -ne 0) { throw "Package failed strict validation: $($Package.FullName)" }
    $PackageId = (& $CappPack identity $Package.FullName | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw "Could not read package identity: $($Package.FullName)" }
    $Manifest = Join-Path $AppDirectory.FullName 'app.toml'
    $ManifestId = (& $CappPack manifest-identity $Manifest | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw "Could not read manifest identity: $Manifest" }
    if ($PackageId -ne $ManifestId) {
        throw "Package identity $PackageId does not match manifest $ManifestId for $($AppDirectory.Name)."
    }
    if (-not $Ids.Add($PackageId)) { throw "Duplicate application ID in bundle: $PackageId" }
    $Packages += $Package
    $Destination = if ($AppDirectory.Name -in $DiagnosticApps) {
        $DiagnosticsDestination
    } else {
        $AppsDestination
    }
    Copy-Item -LiteralPath $Package.FullName -Destination (Join-Path $Destination $Package.Name)
}

$PackageNames = @($Packages | ForEach-Object { $_.Name })
$Manifest = [ordered]@{
    schema_version = 2
    product = 'PicoOS'
    firmware_version = '0.1.0'
    abi = $AbiVersion
    target = 'ClockworkPi PicoCalc / Raspberry Pi Pico 2 W'
    firmware_targets = @($FirmwareTargets | ForEach-Object {
        [ordered]@{
            id = $_.Id
            name = $_.Name
            file = "firmware/$($_.Destination)"
            flash_bytes = $_.FlashBytes
            psram_bytes = $_.PsramBytes
        }
    })
    application_profile = 'portable-capp-v0-rp2350-arm-s'
    packages = $PackageNames
}
[IO.File]::WriteAllText((Join-Path $BundleRoot 'bundle.json'),
    ($Manifest | ConvertTo-Json -Depth 5) + "`n", [Text.UTF8Encoding]::new($false))

$Readme = @'
PicoOS development bundle

- Standard Raspberry Pi Pico 2 W: flash firmware/picoos-pico2w.uf2.
- This bundle supports only the standard Pico 2 W. Plus development is deferred.
- Follow docs/HARDWARE_TEST.md in this bundle; do not flash this UF2 to a Plus.
- Copy the contents of sdcard/ to the root of a FAT32 SD card.
- Application packages use the standard Pico 2 W memory profile without PSRAM.
- Find Display + Input and the other test apps in PicoOS / Diagnostics.
- sdcard/shared is the public user/app exchange folder shown as Shared.
- Set up eight saved Wi-Fi networks with F5 / WI-FI; see docs/WIFI_SETUP.md.
- Provisional static WIZ850io settings are documented in
  sdcard/picoos/wired.cfg.example; current firmware keeps wired Ethernet disabled.
- SHA256SUMS records the exact generated firmware and package bytes.
- Native execution remains gated until physical bring-up is completed.
'@
[IO.File]::WriteAllText((Join-Path $BundleRoot 'README.txt'), $Readme,
    [Text.UTF8Encoding]::new($false))
$BundleDocs = Join-Path $BundleRoot 'docs'
New-Item -ItemType Directory -Path $BundleDocs | Out-Null
foreach ($Document in @('HARDWARE_TEST.md', 'RTOS_PLAN.md', 'PREHARDWARE_AUDIT.md',
                        'FEATURE_VALIDATION.md', 'LCD_DIAGNOSTIC.md', 'APP_DEVELOPMENT.md', 'APP_ABI.md',
                        'SHELL_USE.md', 'WIFI_SETUP.md', 'FIRMWARE_READINESS.md', 'SSH_TERMINAL.md', 'USB_FILE_TRANSFER.md',
                        'CALCULATOR_GRAPHING.md', 'CALCULATOR_VARIABLES.md')) {
    Copy-Item -LiteralPath (Join-Path $ProjectRoot "docs/$Document") -Destination $BundleDocs
}
. (Join-Path $PSScriptRoot 'ssh-notices.ps1')
Copy-SshNotices -ProjectRoot $ProjectRoot -Destination (Join-Path $BundleDocs 'licenses')
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'apps/calculator/licenses/newlib.txt') `
    -Destination (Join-Path $BundleDocs 'licenses/newlib.txt')
$CalculatorGuide = Get-Content -LiteralPath (Join-Path $ProjectRoot 'apps/calculator/README.md') -Raw
$CalculatorGuide = $CalculatorGuide.Replace('../../docs/', '').Replace('../../proofs/', '')
Set-Content -LiteralPath (Join-Path $BundleDocs 'CALCULATOR.md') -Value $CalculatorGuide -Encoding utf8
foreach ($CalculatorProof in @('CALCULATOR_OVERHAUL_2026-11-14.md', 'CALCULATOR_REVIEW_2026-11-14.md')) {
    Copy-Item -LiteralPath (Join-Path $ProjectRoot "proofs/$CalculatorProof") -Destination $BundleDocs
}
$BundleScripts = Join-Path $BundleRoot 'scripts'
New-Item -ItemType Directory -Path $BundleScripts | Out-Null
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/capture-serial.ps1') -Destination $BundleScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/usb-files.ps1') -Destination $BundleScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/usb-test.ps1') -Destination $BundleScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/network-test-listener.ps1') -Destination $BundleScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/print-capture-listener.ps1') -Destination $BundleScripts

$Files = @(Get-ChildItem -LiteralPath $BundleRoot -File -Recurse | Sort-Object {
    [IO.Path]::GetRelativePath($BundleRoot, $_.FullName).Replace('\', '/')
})
$ChecksumLines = foreach ($File in $Files) {
    $Relative = [IO.Path]::GetRelativePath($BundleRoot, $File.FullName).Replace('\', '/')
    $Hash = (Get-FileHash -LiteralPath $File.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$Hash  $Relative"
}
[IO.File]::WriteAllLines((Join-Path $BundleRoot 'SHA256SUMS'), $ChecksumLines,
    [Text.UTF8Encoding]::new($false))
Write-Output "Bundle ready: $BundleRoot"
