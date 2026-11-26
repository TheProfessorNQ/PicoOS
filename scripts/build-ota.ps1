[CmdletBinding()]
param([Parameter(Mandatory)][uint32]$Sequence,
      [Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    & ./scripts/apps.ps1 build -Configuration Release
    & ./scripts/firmware.ps1 build -Configuration Release -Target pico2w -ValidationFeatures storage -ScreenCapture -ControllerUpdate -BluetoothData -Ota -Stage2FixtureHeader firmware/profiles/everyday.hpp
    & ./scripts/sign-ota.ps1 -Sequence $Sequence -Destination $Destination
    & ./scripts/test-ota.ps1 -Package (Join-Path $Destination 'stable.pup')
} finally { Pop-Location }
