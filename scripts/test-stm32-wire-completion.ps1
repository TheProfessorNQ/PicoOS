[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Lock = Get-Content (Join-Path $Root 'dependencies.lock.json') -Raw | ConvertFrom-Json
$Core = $Lock.local_dependencies.stm32_arduino_core
$CoreRoot = Join-Path $Root "$($Lock.local_dependencies.arduino_cli.data_directory)/packages/STMicroelectronics/hardware/stm32/$($Core.version)"
$Hal = Join-Path $CoreRoot $Core.i2c_completion_adapter.upstream_file
if ((Get-FileHash -LiteralPath $Hal -Algorithm SHA256).Hash -ne $Core.i2c_completion_adapter.upstream_sha256) { throw 'Pinned HAL changed; review the completion adapter.' }
$Text = [IO.File]::ReadAllText($Hal)
$Extract = ''
foreach ($Name in @('I2C_SlaveReceive_BTF','I2C_SlaveReceive_RXNE','I2C_SlaveTransmit_BTF','I2C_SlaveTransmit_TXE','I2C_Slave_STOPF')) {
    $Match = [regex]::Match($Text, ('static void '+$Name+'\([^;{]*\)\s*\{'))
    if (!$Match.Success) { throw "Missing HAL function $Name" }
    $Depth=1; $End=$Match.Index+$Match.Length
    while ($Depth -gt 0 -and $End -lt $Text.Length) {
        if ($Text[$End] -eq '{') { ++$Depth }
        if ($Text[$End] -eq '}') { --$Depth }
        ++$End
    }
    if ($Depth -ne 0) { throw 'Unbalanced HAL function' }
    $Extract += $Text.Substring($Match.Index,$End-$Match.Index)+"`n"
}
$Output = Join-Path $Root 'build/stm32-wire-completion'
$null = New-Item -ItemType Directory -Force -Path $Output
[IO.File]::WriteAllText((Join-Path $Output 'stm32_wire_hal_extract.hpp'),$Extract)
. (Join-Path $PSScriptRoot 'visual-studio.ps1')
Import-CalcVisualStudioEnvironment (Find-CalcVisualStudioRoot)
& cl.exe /nologo /EHsc /std:c++20 /W4 /WX "/I$Output" "/I$Root/tests/host/stm32_wire_stubs" `
    "$Root/tests/host/test_stm32_wire_completion.cpp" "$Root/controller/stock/picocalc_keyboard/picoos_i2c_irq.cpp" `
    "/Fo$Output/" "/Fe$Output/check.exe"
if ($LASTEXITCODE -ne 0) { throw 'Wire completion test compilation failed.' }
& (Join-Path $Output 'check.exe')
if ($LASTEXITCODE -ne 0) { throw 'Wire completion test failed.' }
