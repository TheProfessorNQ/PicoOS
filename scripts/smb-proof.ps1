[CmdletBinding()]
param(
    [ValidateSet('pico2w', 'pico-plus2w')]
    [string]$Target = 'pico2w'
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
$BuildDirectory = Join-Path $ProjectRoot "build\smb-proof-$Target"

$ExpectedFreeRtos = '8a59a4b19bf72977819feddef87d41163ced7004'
$ExpectedFreeRtosPort = 'bae4c7aa19009825ba48071a8fe25dcb8be84880'
$ExpectedLibSmb2 = '2bcb014b23a8c8cccf534eea8bda2fe5df453cfd'

. (Join-Path $PSScriptRoot 'visual-studio.ps1')
$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot

foreach ($RequiredPath in @($PicoSdkPath, $ArmBin, $PicotoolPath, $Python,
        $FreeRtosPath, $LibSmb2Path)) {
    if (-not (Test-Path -LiteralPath $RequiredPath)) {
        throw "SMB proof dependency is missing: $RequiredPath`nSee proofs/smb-transport/README.md."
    }
}

$FreeRtosCommit = (& git -C $FreeRtosPath rev-parse HEAD).Trim()
$FreeRtosPortCommit = (& git -C (Join-Path $FreeRtosPath 'portable\ThirdParty\Community-Supported-Ports') rev-parse HEAD).Trim()
$LibSmb2Commit = (& git -C $LibSmb2Path rev-parse HEAD).Trim()
if ($FreeRtosCommit -ne $ExpectedFreeRtos -or
    $FreeRtosPortCommit -ne $ExpectedFreeRtosPort -or
    $LibSmb2Commit -ne $ExpectedLibSmb2) {
    throw 'SMB proof dependency commit does not match the reviewed source.'
}

Import-CalcVisualStudioEnvironment $VisualStudioRoot
$env:PICO_SDK_PATH = $PicoSdkPath
$env:PICO_TOOLCHAIN_PATH = Split-Path -Parent $ArmBin
$env:PICOTOOL_FETCH_FROM_GIT_PATH = $PicotoolPath
$env:PATH = "$ArmBin;$env:PATH"

& $CMake `
    -S (Join-Path $ProjectRoot 'proofs\smb-transport') `
    -B $BuildDirectory `
    -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$Ninja" `
    -DCMAKE_BUILD_TYPE=MinSizeRel `
    "-DPICO_BOARD=$Board" `
    -DPICO_PLATFORM=rp2350-arm-s `
    "-DPICO_SDK_PATH=$PicoSdkPath" `
    "-DPICO_TOOLCHAIN_PATH=$env:PICO_TOOLCHAIN_PATH" `
    "-DPython3_EXECUTABLE=$Python" `
    "-DFREERTOS_KERNEL_PATH=$FreeRtosPath" `
    "-DLIBSMB2_PATH=$LibSmb2Path"
if ($LASTEXITCODE -ne 0) { throw "SMB proof configure failed with exit code $LASTEXITCODE." }

& $CMake --build $BuildDirectory
if ($LASTEXITCODE -ne 0) { throw "SMB proof build failed with exit code $LASTEXITCODE." }

$Binary = Join-Path $BuildDirectory 'picoos-smb-proof.bin'
$Elf = Join-Path $BuildDirectory 'picoos-smb-proof.elf'
$Map = Join-Path $BuildDirectory 'picoos-smb-proof.elf.map'
if (-not (Test-Path -LiteralPath $Binary) -or
    -not (Test-Path -LiteralPath $Elf) -or
    -not (Test-Path -LiteralPath $Map)) {
    throw 'SMB proof build did not produce its expected binary and map.'
}
Write-Output ("SMB proof {0}: binary={1} bytes map={2}" -f
    $Target, (Get-Item -LiteralPath $Binary).Length, $Map)
& (Join-Path $ArmBin 'arm-none-eabi-size.exe') $Elf
if ($LASTEXITCODE -ne 0) { throw "SMB proof size report failed with exit code $LASTEXITCODE." }
