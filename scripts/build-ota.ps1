[CmdletBinding()]
param([Parameter(Mandatory)][uint32]$Sequence,
      [switch]$IncludeApps,
      [Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    if ($IncludeApps) { & ./scripts/apps.ps1 build -Configuration Release }
    & ./scripts/firmware.ps1 build -Configuration Release -Target pico2w -ValidationFeatures storage -ScreenCapture -ControllerUpdate -BluetoothData -Ota -Stage2FixtureHeader firmware/profiles/everyday.hpp
    & ./scripts/sign-ota.ps1 -Sequence $Sequence -Destination $Destination -IncludeApps:$IncludeApps
    & ./scripts/test-ota.ps1 -Package (Join-Path $Destination 'stable.pup')
} finally { Pop-Location }
