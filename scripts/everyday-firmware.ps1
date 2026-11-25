[CmdletBinding()]
param([switch]$RemoteInputForTesting)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Push-Location $root
try {
    # Reuse the standard-board storage build cache. The source-controlled
    # profile enables ordinary package admission and per-connection TCP routing.
    $options = if ($RemoteInputForTesting) {
        @{ RemoteUiTest = $true }
    } else {
        @{ ScreenCapture = $true; BluetoothData = $true; ControllerUpdate = $true }
    }
    & ./scripts/firmware.ps1 -Configuration Release -Target pico2w `
        -ValidationFeatures storage -Stage2FixtureHeader firmware/profiles/everyday.hpp @options
    if ($LASTEXITCODE) { throw 'Everyday firmware build failed.' }
    $variant = if ($RemoteInputForTesting) { 'remote-ui' } else { 'capture-controller-update-bluetooth-data' }
    $name = if ($RemoteInputForTesting) { 'PicoOS Remote Input - Pico 2 W.uf2' } else { 'PicoOS Everyday - Pico 2 W.uf2' }
    Copy-Item -LiteralPath "build/firmware-pico2w-validation-storage-$variant/picoos.uf2" -Destination (Join-Path outputs $name)
} finally { Pop-Location }
