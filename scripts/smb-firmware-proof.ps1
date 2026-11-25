[CmdletBinding()]
param(
    [ValidateSet('pico2w', 'pico-plus2w')]
    [string]$Target = 'pico2w',

    [switch]$BareRuntimeLab
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$PicoSdkPath = Join-Path $ProjectRoot '.deps\pico-sdk'
$ArmBin = Join-Path $ProjectRoot '.deps\arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi\bin'
$PicotoolPath = Join-Path $ProjectRoot '.deps\pico-tools'
$Python = Join-Path $ProjectRoot '.deps\python-build\python.exe'
$FreeRtosPath = Join-Path $ProjectRoot '.deps\FreeRTOS-Kernel-V11.3.2'
$LibSmb2Path = Join-Path $ProjectRoot '.deps\libsmb2-6.3'
$Board = if ($Target -eq 'pico2w') { 'pico2_w' } else { 'pimoroni_pico_plus2_w_rp2350' }
$BuildName = if ($BareRuntimeLab) { "smb-runtime-lab-$Target" } else { "smb-firmware-proof-$Target" }
$BuildDirectory = Join-Path $ProjectRoot "build\$BuildName"
$Lock = Get-Content -LiteralPath (Join-Path $ProjectRoot 'dependencies.lock.json') -Raw |
    ConvertFrom-Json

. (Join-Path $PSScriptRoot 'visual-studio.ps1')
$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot

foreach ($RequiredPath in @($PicoSdkPath, $ArmBin, $PicotoolPath, $Python,
        $FreeRtosPath, $LibSmb2Path)) {
    if (-not (Test-Path -LiteralPath $RequiredPath)) {
        throw "Combined SMB proof dependency is missing: $RequiredPath`nRun scripts/bootstrap.ps1."
    }
}

$FreeRtosCommit = (& git -C $FreeRtosPath rev-parse HEAD).Trim()
$FreeRtosPortCommit = (& git -C (Join-Path $FreeRtosPath $Lock.local_dependencies.freertos_kernel.required_submodule) rev-parse HEAD).Trim()
$LibSmb2Commit = (& git -C $LibSmb2Path rev-parse HEAD).Trim()
if ($FreeRtosCommit -ne $Lock.local_dependencies.freertos_kernel.commit -or
    $FreeRtosPortCommit -ne $Lock.local_dependencies.freertos_kernel.required_submodule_commit -or
    $LibSmb2Commit -ne $Lock.local_dependencies.libsmb2.commit) {
    throw 'Combined SMB proof dependency commit does not match dependencies.lock.json.'
}

Import-CalcVisualStudioEnvironment $VisualStudioRoot
$env:PICO_SDK_PATH = $PicoSdkPath
$env:PICO_TOOLCHAIN_PATH = Split-Path -Parent $ArmBin
$env:PICOTOOL_FETCH_FROM_GIT_PATH = $PicotoolPath
$env:PATH = "$ArmBin;$env:PATH"

& $CMake `
    -S (Join-Path $ProjectRoot 'firmware') `
    -B $BuildDirectory `
    -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$Ninja" `
    -DCMAKE_BUILD_TYPE=MinSizeRel `
    "-DPICO_BOARD=$Board" `
    -DPICO_PLATFORM=rp2350-arm-s `
    "-DPICO_SDK_PATH=$PicoSdkPath" `
    "-DPICO_TOOLCHAIN_PATH=$env:PICO_TOOLCHAIN_PATH" `
    "-DPython3_EXECUTABLE=$Python" `
    ("-DPICOOS_BARE_PICO_RUNTIME_LAB={0}" -f $(if ($BareRuntimeLab) { 'ON' } else { 'OFF' })) `
    "-DFREERTOS_KERNEL_PATH=$FreeRtosPath" `
    "-DLIBSMB2_PATH=$LibSmb2Path"
if ($LASTEXITCODE -ne 0) { throw "Combined SMB proof configure failed with exit code $LASTEXITCODE." }

& $CMake --build $BuildDirectory
if ($LASTEXITCODE -ne 0) { throw "Combined SMB proof build failed with exit code $LASTEXITCODE." }

$Binary = Join-Path $BuildDirectory 'picoos.bin'
$Elf = Join-Path $BuildDirectory 'picoos.elf'
if (-not (Test-Path -LiteralPath $Binary) -or -not (Test-Path -LiteralPath $Elf)) {
    throw 'Combined SMB proof did not produce its expected binary and ELF.'
}
$BinaryBytes = (Get-Item -LiteralPath $Binary).Length
if ($BinaryBytes -gt 1088KB) {
    throw "Production SMB firmware is $BinaryBytes bytes and exceeds the 1,088 KiB resident engineering budget."
}
if ($BareRuntimeLab) {
    Write-Output ("Bare Pico production-runtime lab {0}: binary={1} bytes" -f $Target, $BinaryBytes)
} else {
    Write-Output ("Production SMB firmware regression {0}: binary={1} bytes" -f $Target, $BinaryBytes)
}
& (Join-Path $ArmBin 'arm-none-eabi-size.exe') $Elf
if ($LASTEXITCODE -ne 0) { throw "Combined SMB proof size report failed with exit code $LASTEXITCODE." }
