[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

Push-Location $ProjectRoot
try {
    & (Join-Path $PSScriptRoot 'dev.ps1') doctor
    if ($LASTEXITCODE -ne 0) { throw 'Dependency doctor failed.' }
    & (Join-Path $PSScriptRoot 'dev.ps1') all -Configuration Release
    if ($LASTEXITCODE -ne 0) { throw 'Release host build or tests failed.' }
    & (Join-Path $ProjectRoot 'tests/host/remote-ui-frame-test.ps1')
    & (Join-Path $PSScriptRoot 'stm32-firmware.ps1') doctor
    if ($LASTEXITCODE -ne 0) { throw 'STM32 controller dependency doctor failed.' }
    & (Join-Path $PSScriptRoot 'stm32-firmware.ps1') baseline
    if ($LASTEXITCODE -ne 0) { throw 'Pinned upstream STM32 controller baseline build failed.' }
    & (Join-Path $PSScriptRoot 'stm32-firmware.ps1') logic-proof
    if ($LASTEXITCODE -ne 0) { throw 'Portable STM32 controller logic proof failed.' }
    & (Join-Path $PSScriptRoot 'stm32-firmware.ps1') backlight-proof
    if ($LASTEXITCODE -ne 0) { throw 'STM32 backlight board adapter proof failed.' }
    & (Join-Path $PSScriptRoot 'apps.ps1') all -Configuration Release
    if ($LASTEXITCODE -ne 0) { throw 'Release application build failed.' }
    & (Join-Path $PSScriptRoot 'firmware.ps1') -Configuration Release -Target pico2w
    if ($LASTEXITCODE -ne 0) { throw 'Release Pico 2 W firmware build failed.' }
    & (Join-Path $PSScriptRoot 'bundle.ps1') -Configuration Release -SkipBuild
    if ($LASTEXITCODE -ne 0) { throw 'Bundle assembly failed.' }
    & (Join-Path $PSScriptRoot 'package-emulator.ps1') -SkipAppBuild
    if ($LASTEXITCODE -ne 0) { throw 'Portable emulator packaging failed.' }
    Write-Output 'PicoOS verification passed: host tests, STM32 upstream baseline, logic and backlight proofs, apps, standard Pico 2 W firmware, SD bundle, and portable emulator. Pico Plus 2 W development is deferred.'
}
finally {
    Pop-Location
}
