[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Lock = Get-Content -LiteralPath (Join-Path $ProjectRoot 'dependencies.lock.json') -Raw | ConvertFrom-Json
$BuildDirectory = Join-Path $ProjectRoot 'build/lcd-lab-pico2w'
$PicoSdkPath = Join-Path $ProjectRoot $Lock.local_dependencies.pico_sdk.install_directory
$ArmRoot = Join-Path $ProjectRoot $Lock.local_dependencies.arm_gnu_toolchain.install_directory
$ArmBin = Join-Path $ArmRoot 'bin'
$PicotoolPath = Join-Path $ProjectRoot $Lock.local_dependencies.picotool.install_directory
$Python = Join-Path $ProjectRoot $Lock.local_dependencies.python_build_tool.install_directory 'python.exe'
. (Join-Path $PSScriptRoot 'visual-studio.ps1')
$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot
foreach ($Required in @($CMake, $Ninja, $Python,
    (Join-Path $PicoSdkPath 'pico_sdk_init.cmake'),
    (Join-Path $ArmBin 'arm-none-eabi-gcc.exe'),
    (Join-Path $PicotoolPath 'picotool/picotool.exe'))) {
    if (-not (Test-Path -LiteralPath $Required)) { throw "Missing dependency: $Required. Run scripts/bootstrap.ps1." }
}
Import-CalcVisualStudioEnvironment $VisualStudioRoot
$env:PICO_SDK_PATH = $PicoSdkPath
$env:PICO_TOOLCHAIN_PATH = $ArmRoot
$env:PICOTOOL_FETCH_FROM_GIT_PATH = $PicotoolPath
$env:PATH = "$ArmBin;$env:PATH"
& $CMake -S (Join-Path $ProjectRoot 'firmware') -B $BuildDirectory -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$Ninja" -DCMAKE_BUILD_TYPE=Release `
    -DPICO_BOARD=pico2_w -DPICO_PLATFORM=rp2350-arm-s -DPICOOS_LCD_LAB_FIRMWARE=ON `
    "-DPICO_SDK_PATH=$PicoSdkPath" "-DPICO_TOOLCHAIN_PATH=$ArmRoot" "-DPython3_EXECUTABLE=$Python"
if ($LASTEXITCODE -ne 0) { throw "LCD diagnostic configure failed: $LASTEXITCODE" }
& $CMake --build $BuildDirectory --target picoos-lcd-lab --parallel 4
if ($LASTEXITCODE -ne 0) { throw "LCD diagnostic build failed: $LASTEXITCODE" }
$OutputDirectory = Join-Path $ProjectRoot 'outputs'
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$Destination = Join-Path $OutputDirectory 'PicoOS LCD Diagnostic - Pico 2 W.uf2'
Copy-Item -LiteralPath (Join-Path $BuildDirectory 'picoos-lcd-lab.uf2') -Destination $Destination
Get-FileHash -LiteralPath $Destination -Algorithm SHA256
