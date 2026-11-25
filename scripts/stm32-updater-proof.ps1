[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Lock = Get-Content -LiteralPath (Join-Path $Root 'dependencies.lock.json') -Raw | ConvertFrom-Json
$CompilerVersion = ($Lock.local_dependencies.stm32_arduino_core.transitive_tools | Where-Object name -eq 'xpack-arm-none-eabi-gcc').version
$Bin = Join-Path $Root "$($Lock.local_dependencies.arduino_cli.data_directory)/packages/STMicroelectronics/tools/xpack-arm-none-eabi-gcc/$CompilerVersion/bin"
$Compiler = Join-Path $Bin 'arm-none-eabi-g++.exe'
if (-not (Test-Path -LiteralPath $Compiler)) { throw 'Pinned STM32 compiler missing; run bootstrap first.' }
$Output = Join-Path $Root 'build/stm32-updater-proof'
New-Item -ItemType Directory -Force -Path $Output | Out-Null
$Sources = @('controller/src/updater.cpp', 'controller/src/update_flash.cpp', 'controller/src/update_i2c.cpp',
    'controller/boards/picocalc/update_flash_mmio.cpp', 'controller/boards/picocalc/update_i2c_mmio.cpp',
    'controller/proofs/updater_link/start.cpp')
$Objects = @()
foreach ($Source in $Sources) {
    $Object = Join-Path $Output ((Split-Path $Source -Leaf) + '.o')
    & $Compiler -mcpu=cortex-m3 -mthumb -Os -std=c++20 -ffreestanding -fno-builtin -fno-exceptions -fno-rtti `
        -fno-threadsafe-statics -fno-unwind-tables -fno-asynchronous-unwind-tables -fstack-usage `
        -Wall -Wextra -Werror -I (Join-Path $Root 'controller/include') -c (Join-Path $Root $Source) -o $Object
    if ($LASTEXITCODE -ne 0) { throw "Updater compilation failed: $Source" }
    $Objects += $Object
}
$Elf = Join-Path $Output 'updater-NOT-FLASHABLE.elf'
& $Compiler -mcpu=cortex-m3 -mthumb -nostdlib '-Wl,--no-undefined' `
    '-T' (Join-Path $Root 'controller/proofs/updater_link/layout.ld') "-Wl,-Map=$Output/updater.map" `
    @Objects -lgcc -o $Elf
if ($LASTEXITCODE -ne 0) { throw 'Updater link/size proof failed.' }
& (Join-Path $Bin 'arm-none-eabi-size.exe') $Elf
if ($LASTEXITCODE -ne 0) { throw 'Updater size inspection failed.' }
Write-Output 'NOT FLASHABLE: receiver, flash and polled I2C MMIO only; safe power/startup/board loop still required.'
Write-Output "ELF SHA256: $((Get-FileHash -LiteralPath $Elf -Algorithm SHA256).Hash)"
