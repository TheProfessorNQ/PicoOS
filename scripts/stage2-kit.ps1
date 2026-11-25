[CmdletBinding()]
param(
    [switch]$Recovery,
    [ValidateSet('none', 'storage', 'printing', 'file-exchange', 'combined', 'psram', 'shared-psram')]
    [string]$Feature = 'none'
)

$ErrorActionPreference = 'Stop'
$Feature = $Feature.ToLowerInvariant()
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if ($Recovery -and $Feature -ne 'none') { throw 'Recovery fault tests and feature tests require separate kits.' }
$Variant = if ($Feature -ne 'none') { "validation-$Feature" }
           elseif ($Recovery) { 'recovery-validation' } else { 'stage2' }
$Kit = Join-Path $ProjectRoot "build/$Variant-kit"
$FixtureRoot = Join-Path $Kit 'sdcard/apps'
$Diagnostics = Join-Path $FixtureRoot 'PicoOS/Diagnostics'
$ImageRoot = Join-Path $Kit 'firmware'
$DocsRoot = Join-Path $Kit 'docs'
$CappPack = Join-Path $ProjectRoot 'build/host-release/tools/capp-pack/capp-pack.exe'
$DisplayInput = Join-Path $ProjectRoot 'build/apps-pico2w/packages/display-input.capp'
New-Item -ItemType Directory -Path $Diagnostics, $ImageRoot, $DocsRoot -Force | Out-Null
# Remove the former generated Plus image so an incremental kit cannot ship it.
# Preserve the deferred target's source and separate firmware build directory.
$DeferredImage = Join-Path $ImageRoot "picoos-pico-plus2w-$Variant.uf2"
if (Test-Path -LiteralPath $DeferredImage) { Remove-Item -LiteralPath $DeferredImage -Force }
Copy-Item -LiteralPath $DisplayInput -Destination $Diagnostics
$XipFixture = Join-Path $FixtureRoot 'loader-check.capp'
& $CappPack fixture $XipFixture
if ($LASTEXITCODE -ne 0) { throw 'Could not generate Loader Check.' }

$Fixtures = @(
    @{ file = 'PicoOS/Diagnostics/display-input.capp'; placement = 'sram' },
    @{ file = 'loader-check.capp'; placement = 'xip' }
)
if ($Feature -ne 'none') {
    # Fixed conformance apps only, each bound to its validated complete seal.
    $ExtraApps = @(if ($Feature -in @('psram', 'shared-psram')) { 'buffered-memory' } else { 'controls'; 'resource-check'; 'files' })
    if ($Feature -eq 'shared-psram') { $ExtraApps += 'shared-memory-network' }
    if ($Feature -in @('printing', 'combined')) { $ExtraApps += 'pdf-maker' }
    if ($Feature -in @('file-exchange', 'combined')) { $ExtraApps += 'network-export' }
    foreach ($App in $ExtraApps) {
        $Source = Join-Path $ProjectRoot "build/apps-pico2w/packages/$App.capp"
        $Relative = "PicoOS/Diagnostics/$App.capp"
        Copy-Item -LiteralPath $Source -Destination (Join-Path $FixtureRoot $Relative) -Force
        $Fixtures += @{ file = $Relative; placement = 'sram' }
    }
    # Correct the old kit's duplicate PDF Maker staging path; never touches a user's card.
    $OldPdfFixture = Join-Path $FixtureRoot 'PicoOS/pdf-maker.capp'
    if (Test-Path -LiteralPath $OldPdfFixture) { Remove-Item -LiteralPath $OldPdfFixture }
    $ConfigRoot = Join-Path $Kit 'sdcard/picoos'
    New-Item -ItemType Directory -Force -Path $ConfigRoot, (Join-Path $Kit 'sdcard/shared') | Out-Null
    Copy-Item -LiteralPath (Join-Path $ProjectRoot 'sdcard/picoos/wifi.cfg.example') -Destination $ConfigRoot
}
$OptionalRoot = Join-Path $Kit 'optional'
if ($Recovery) {
    foreach ($Case in @('update', 'fault', 'watchdog')) {
        $Name = if ($Case -eq 'update') { 'loader-check.capp' } else { "$Case-check.capp" }
        $CaseRoot = Join-Path $OptionalRoot $Case
        New-Item -ItemType Directory -Path $CaseRoot -Force | Out-Null
        $Source = Join-Path $CaseRoot $Name
        & $CappPack fixture-recovery $Case $Source
        if ($LASTEXITCODE -ne 0) { throw "Could not generate the $Case recovery fixture." }
        $Fixtures += @{ file = $Name; placement = 'xip'; source = $Source }
    }
}
if ($Feature -in @('storage', 'combined')) {
    # First ordinary-app hardware acceptance, still bound to one exact package.
    # Calculator 0.9 is relocatable XIP-only and exercises a larger native image.
    $Calculator = Join-Path $ProjectRoot 'build/apps-pico2w/packages/calculator.capp'
    Copy-Item -LiteralPath $Calculator -Destination (Join-Path $FixtureRoot 'PicoOS/calculator.capp')
    $Fixtures += @{ file = 'PicoOS/calculator.capp'; placement = 'xip' }
    if ($Feature -eq 'storage') {
        $Fixtures += @{ file = 'PicoOS/calculator.capp'; placement = 'pinned_xip' }
    }
}
if ($Feature -eq 'storage') {
    # Optional geometry fixtures must be deliberately staged. They fill the
    # standard pin area alongside a four-unit Calculator; never auto-install.
    $EdgeRoot = Join-Path $OptionalRoot 'flash-edge'
    New-Item -ItemType Directory -Force -Path $EdgeRoot | Out-Null
    foreach ($Case in @('filler', 'edge')) {
        $Source = Join-Path $EdgeRoot "flash-$Case.capp"
        & $CappPack fixture-flash-edge $Case $Source
        if ($LASTEXITCODE -ne 0) { throw "Could not generate flash $Case fixture." }
        $Fixtures += @{ file = "PicoOS/Diagnostics/flash-$Case.capp"; placement = 'pinned_xip'; source = $Source }
    }
    # Disposable same-ID executable update; only one version belongs on the SD
    # at a time. Keep the second outside sdcard/ to avoid duplicate identities.
    $PinName = 'PicoOS/Diagnostics/pin-update-check.capp'
    $PinBase = Join-Path $FixtureRoot $PinName
    $PinUpdateRoot = Join-Path $OptionalRoot 'pin-update'
    New-Item -ItemType Directory -Force -Path $PinUpdateRoot | Out-Null
    $PinUpdate = Join-Path $PinUpdateRoot 'pin-update-check.capp'
    & $CappPack fixture-pin-refresh base $PinBase
    if ($LASTEXITCODE -ne 0) { throw 'Could not generate base pin refresh fixture.' }
    & $CappPack fixture-pin-refresh update $PinUpdate
    if ($LASTEXITCODE -ne 0) { throw 'Could not generate updated pin refresh fixture.' }
    foreach ($Source in @($PinBase, $PinUpdate)) {
        foreach ($Placement in @('xip', 'pinned_xip')) {
            $Fixtures += @{ file = $PinName; placement = $Placement; source = $Source }
        }
    }
    # Multiline controls/local-file acceptance, bound to one exact current app.
    Copy-Item -LiteralPath (Join-Path $ProjectRoot 'build/apps-pico2w/packages/notepad.capp') `
        -Destination (Join-Path $FixtureRoot 'PicoOS/notepad.capp')
    $Fixtures += @{ file = 'PicoOS/notepad.capp'; placement = 'sram' }
    Copy-Item -LiteralPath (Join-Path $ProjectRoot 'build/apps-pico2w/packages/character-map.capp') `
        -Destination (Join-Path $FixtureRoot 'PicoOS/character-map.capp')
    $Fixtures += @{ file = 'PicoOS/character-map.capp'; placement = 'sram' }
    # Retained-control migrations: exact current seals only. Local worksheet/
    # block data remains app-private; this does not enable accessory services.
    foreach ($UiApp in @('thermal-adjust','gage-worksheet','grinding-tracker')) {
        Copy-Item -LiteralPath (Join-Path $ProjectRoot "build/apps-pico2w/packages/$UiApp.capp") `
            -Destination (Join-Path $FixtureRoot "PicoOS/$UiApp.capp")
        foreach ($Placement in @('sram','xip')) {
            $Fixtures += @{ file = "PicoOS/$UiApp.capp"; placement = $Placement }
        }
    }
    # Current terminal builds explicitly admitted for supervised UI/network
    # acceptance. This does not enable automatic network-command execution.
    foreach ($Terminal in @('ssh-terminal', 'tcp-terminal')) {
        Copy-Item -LiteralPath (Join-Path $ProjectRoot "build/apps-pico2w/packages/$Terminal.capp") `
            -Destination (Join-Path $FixtureRoot "PicoOS/$Terminal.capp")
        $Placements = if ($Terminal -eq 'ssh-terminal') { @('xip','pinned_xip') } else { @('sram','xip') }
        foreach ($Placement in $Placements) {
            $Fixtures += @{ file = "PicoOS/$Terminal.capp"; placement = $Placement }
        }
    }
    # Pinning changes placement, not the package seal. Permit both states for
    # these exact hybrid fixtures so the pin/launch/unpin test can actually run.
    $Fixtures += @($Fixtures | Where-Object { $_.placement -eq 'sram' } |
        ForEach-Object { @{ file = $_.file; placement = 'pinned_xip' } })
}
# Everyday apps may be placed on the main screen or in the supplied folder.
# These aliases preserve exact seals/placements; they do not admit other apps.
# Install one copy only: the catalog still rejects duplicate application IDs.
$HomeApps = @('calculator','notepad','character-map','thermal-adjust',
    'gage-worksheet','grinding-tracker','ssh-terminal','tcp-terminal')
$Fixtures += @($Fixtures | Where-Object {
    $_.file -match '^PicoOS/([^/]+)\.capp$' -and $Matches[1] -in $HomeApps
} | ForEach-Object {
    @{ file = [IO.Path]::GetFileName($_.file); placement = $_.placement;
       source = (Join-Path $FixtureRoot $_.file) }
})
# Root Diagnostics is the current installed layout; admit the same sealed
# fixture there without copying a second package/application identity.
$Fixtures += @($Fixtures | Where-Object { $_.file.StartsWith('PicoOS/Diagnostics/') } | ForEach-Object {
    @{ file = $_.file.Substring('PicoOS/'.Length); placement = $_.placement;
       source = (Join-Path $FixtureRoot $_.file) }
})
$Initializer = foreach ($Fixture in $Fixtures) {
    $Path = if ($Fixture.source) { $Fixture.source } else { Join-Path $FixtureRoot $Fixture.file }
    & $CappPack validate $Path | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Invalid Stage 2 fixture $Path." }
    $Bytes = [IO.File]::ReadAllBytes($Path)
    $Digest = ($Bytes[($Bytes.Length - 32)..($Bytes.Length - 1)] |
        ForEach-Object { '0x{0:x2}U' -f $_ }) -join ', '
    "    {""0:/apps/$($Fixture.file)"", calc::capp::ApplicationPlacement::$($Fixture.placement), {$Digest}},"
}

$Header = Join-Path $Kit 'fixture-allowlist.hpp'
$HeaderPrefix = @'
#pragma once
#include <array>
#include <calc/application_memory.hpp>
#include <calc/sha256.hpp>
struct Stage2Fixture {
    const char* path;
    calc::capp::ApplicationPlacement placement;
    calc::capp::Sha256Digest digest;
};
'@
$LaunchMode = if ($Feature -ne 'none') { "feature-$Feature-validation-only" }
              elseif ($Recovery) { 'recovery-validation-only' } else { 'stage2-validation-only' }
@($HeaderPrefix; "inline constexpr char fixture_launch_mode[] = `"$LaunchMode`";";
    "inline constexpr std::array<Stage2Fixture, $($Fixtures.Count)> stage2_fixtures{{";
    $Initializer; '}};') |
    Set-Content -LiteralPath $Header -Encoding ascii

foreach ($Target in @('pico2w')) {
    $Parameters = @{ Configuration = 'Release'; Target = $Target; Stage2FixtureHeader = $Header;
        RecoveryValidation = $Recovery; ValidationFeatures = $Feature }
    & (Join-Path $PSScriptRoot 'firmware.ps1') @Parameters
    $Image = Join-Path $ProjectRoot "build/firmware-$Target-$Variant/picoos.uf2"
    Copy-Item -LiteralPath $Image -Destination (Join-Path $ImageRoot "picoos-$Target-$Variant.uf2")
}

$Readme = @'
PicoOS Stage 2 validation kit

Standard Raspberry Pi Pico 2 W only. Pico Plus 2 W development is deferred.

Use after the Stage 1 results have been reviewed.
Follow Stage 2 in docs/HARDWARE_TEST.md. The same guide is in the Stage 1 kit.

Keep the matching Stage 1 UF2 as the recovery image.
With power off, copy the contents of sdcard/ into the Stage 1 FAT32 card root.
Merge folders and use this kit's exact Display + Input copy at its existing path.
Use only the Stage 2 UF2 for the exact compute module fitted to the Calc.

Display + Input exercises RAM launch and keyboard events.
Loader Check exercises the transient flash cache and should return immediately.
This image authorizes only the exact copies of those two packages in this kit.
'@
if ($Recovery) {
    $Readme = @'
PicoOS recovery validation kit

Standard Raspberry Pi Pico 2 W only. Pico Plus 2 W development is deferred.

Use this kit only after Stage 2 passes. Follow docs/HARDWARE_TEST.md under
Recovery validation. Keep the matching Stage 1 UF2 and use a spare SD card.
Start with sdcard/. Add one case at a time from optional/ as the guide directs.
Fault Check and Watchdog Check intentionally reset the board when launched.
'@
}
if ($Feature -ne 'none') {
    $Readme = @"
PicoOS restricted feature validation: $Feature

Standard Pico 2 W only. Use after Stage 1, Stage 2 and recovery tests pass.
Follow docs/FEATURE_VALIDATION.md. Keep the matching Stage 1 recovery UF2.
Use a disposable test SD card and test share. No credentials are included.
Merge this kit's sdcard/ into the Stage 1 test card, keeping the factory
keyboard controller. Only this kit's exact listed packages can launch.
Do not copy a second copy of an app already present at another path: replace
its old package to avoid duplicate app IDs. Everyday apps may also live directly
in /apps; both locations use the same exact package/placement checks. Preserve
the user's chosen location when updating. PDF Maker belongs in Diagnostics.

The firmware enables only the named test features. Bluetooth remains locked.
Accessory access requires the feature-specific admission below. This kit is a
test candidate, not an acceptance result.
"@
}
Set-Content -LiteralPath (Join-Path $Kit 'README.txt') -Value $Readme -Encoding ascii
if ($Feature -eq 'shared-psram') {
    Add-Content -LiteralPath (Join-Path $Kit 'README.txt') -Encoding ascii -Value @'

SHARED PSRAM CANDIDATE: this image enables the aligned W5500 owner using
/shared/w5500-test.cfg. No config is supplied.
Memory remains unavailable until PSRAM_SHARED with -ConfirmAlignedColdBoot.
Read the shared section of docs/PSRAM_TEST.md before any physical use. Admission
does not persist across resets. Do not use PSRAM_ISOLATED with this wiring.
This is not the everyday firmware and is not hardware acceptance.
'@
}
if ($Feature -eq 'psram') {
    Add-Content -LiteralPath (Join-Path $Kit 'README.txt') -Encoding ascii -Value @'

PSRAM: read docs/PSRAM_TEST.md before admission. J703 must be disconnected and
the Calc cold power-cycled. Memory remains unavailable until explicit
PSRAM_ISOLATED admission; never use this image to test an attached accessory.
This kit uses ABI 0.21; preserve the old matching demo and SD packages.
'@
}
if ($Feature -eq 'storage') {
    Add-Content -LiteralPath (Join-Path $Kit 'README.txt') -Encoding ascii -Value @'

Controls Demo includes the Slider page with Left/Right/None value placement.
Character Map includes cell-level symbol navigation and incremental detail text.
Thermal Adjust, Gage Worksheet and Grind Tracker are admitted by exact current
seals for retained-control/local-data acceptance. Their data files are not
included or replaced by this kit. Universal Remote remains excluded.
SSH Terminal and TCP Terminal are admitted by exact package seals for manual
UI/network acceptance; adding them does not run a connection automatically.
See docs/UI_CONTROLS.md, docs/SSH_TERMINAL.md and docs/TCP_TERMINAL.md.

Pin Update Check: base 0.1.0 is in sdcard/apps/PicoOS/Diagnostics.
optional/pin-update/pin-update-check.capp is version 0.2.0 of the SAME app.
Replace the base at its existing SD path; never install both copies together.
Both exact versions allow transient and pinned XIP execution. Follow the
pin-refresh sequence in docs/FEATURE_VALIDATION.md; no deliberate crash needed.

optional/flash-edge contains Flash Space Filler (31 units) and Flash Edge Check
(one unit). Both are admitted only when pinned. Stage deliberately and follow
the standard-board edge sequence in docs/FEATURE_VALIDATION.md; these are not
ordinary apps and must not be launched from the transient cache.
'@
}
$GuideNames = @('HARDWARE_TEST.md', 'LAUNCHER_CATALOG.md', 'LAUNCHER_LAYOUT.md', 'WIFI_SETUP.md', 'RTOS_PLAN.md', 'PREHARDWARE_AUDIT.md', 'FEATURE_VALIDATION.md', 'LCD_DIAGNOSTIC.md', 'USB_FILE_TRANSFER.md')
if ($Feature -ne 'none') { $GuideNames += @('PRINTING.md', 'NETWORK_EXPORT.md') }
if ($Feature -in @('psram', 'shared-psram')) { $GuideNames += @('PSRAM_TEST.md', 'MAINBOARD_PSRAM_PLAN.md') }
if ($Feature -eq 'storage') { $GuideNames += @('UI_CONTROLS.md', 'SSH_TERMINAL.md', 'TCP_TERMINAL.md') }
foreach ($Guide in $GuideNames) {
    Copy-Item -LiteralPath (Join-Path $ProjectRoot "docs/$Guide") -Destination $DocsRoot
}
$TransferScripts = Join-Path $Kit 'scripts'
$null = New-Item -ItemType Directory -Path $TransferScripts -Force
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/usb-files.ps1') -Destination $TransferScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/usb-test.ps1') -Destination $TransferScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/verify-smb-matrix.ps1') -Destination $TransferScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/network-test-listener.ps1') -Destination $TransferScripts
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/print-capture-listener.ps1') -Destination $TransferScripts
$HashRoots = @((Join-Path $Kit 'sdcard'), $ImageRoot, $DocsRoot, $TransferScripts)
if ($Recovery -or $Feature -eq 'storage') { $HashRoots += $OptionalRoot }
Get-ChildItem -LiteralPath $HashRoots -File -Recurse |
    Sort-Object FullName | ForEach-Object {
        $Hash = (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant()
        "$Hash  $([IO.Path]::GetRelativePath($Kit, $_.FullName).Replace('\', '/'))"
    } | Set-Content -LiteralPath (Join-Path $Kit 'SHA256SUMS') -Encoding ascii
Write-Output "Validation kit ready: $Kit"
