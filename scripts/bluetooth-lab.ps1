[CmdletBinding()]
param(
    [ValidateSet('configure', 'build', 'all', 'clean')]
    [string]$Action = 'all',

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [ValidateSet('pico2w', 'pico-plus2w')]
    [string]$Target = 'pico2w'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Lock = Get-Content -LiteralPath (Join-Path $ProjectRoot 'dependencies.lock.json') -Raw |
    ConvertFrom-Json
$TargetDefinition = $Lock.firmware_targets | Where-Object { $_.id -eq $Target }
if ($null -eq $TargetDefinition) { throw "Unknown Bluetooth lab target: $Target" }

$BuildDirectory = Join-Path $ProjectRoot "build\bluetooth-lab-$Target"
$PicoSdkPath = Join-Path $ProjectRoot $Lock.local_dependencies.pico_sdk.install_directory
$ArmRoot = Join-Path $ProjectRoot $Lock.local_dependencies.arm_gnu_toolchain.install_directory
$ArmBin = Join-Path $ArmRoot 'bin'
$PicotoolPath = Join-Path $ProjectRoot $Lock.local_dependencies.picotool.install_directory
$Python = Join-Path $ProjectRoot $Lock.local_dependencies.python_build_tool.install_directory 'python.exe'
. (Join-Path $PSScriptRoot 'visual-studio.ps1')
$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot

foreach ($RequiredPath in @(
    $CMake,
    $Ninja,
    (Join-Path $PicoSdkPath 'pico_sdk_init.cmake'),
    (Join-Path $PicoSdkPath 'lib\btstack\src\btstack.h'),
    (Join-Path $ArmBin 'arm-none-eabi-gcc.exe'),
    (Join-Path $PicotoolPath 'picotool\picotool.exe'),
    $Python
)) {
    if (-not (Test-Path -LiteralPath $RequiredPath)) {
        throw "Required dependency is missing: $RequiredPath`nRun .\scripts\bootstrap.ps1 first."
    }
}

Import-CalcVisualStudioEnvironment $VisualStudioRoot
$env:PICO_SDK_PATH = $PicoSdkPath
$env:PICO_TOOLCHAIN_PATH = $ArmRoot
$env:PICOTOOL_FETCH_FROM_GIT_PATH = $PicotoolPath
$env:PATH = "$ArmBin;$env:PATH"

function Configure-BluetoothLab {
    & $CMake `
        -S (Join-Path $ProjectRoot 'firmware') `
        -B $BuildDirectory `
        -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$Ninja" `
        "-DCMAKE_BUILD_TYPE=$Configuration" `
        "-DPICO_BOARD=$($TargetDefinition.pico_board)" `
        -DPICO_PLATFORM=rp2350-arm-s `
        -DPICOOS_BLUETOOTH_LAB_FIRMWARE=ON `
        "-DPICO_SDK_PATH=$PicoSdkPath" `
        "-DPICO_TOOLCHAIN_PATH=$ArmRoot" `
        "-DPython3_EXECUTABLE=$Python"
    if ($LASTEXITCODE -ne 0) {
        throw "Bluetooth lab configure failed with exit code $LASTEXITCODE."
    }
}

function Build-BluetoothLab {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDirectory 'CMakeCache.txt'))) {
        Configure-BluetoothLab
    }
    & $CMake --build $BuildDirectory --target picoos-bluetooth-lab
    if ($LASTEXITCODE -ne 0) {
        throw "Bluetooth lab build failed with exit code $LASTEXITCODE."
    }
    $Uf2 = Join-Path $BuildDirectory 'picoos-bluetooth-lab.uf2'
    if (-not (Test-Path -LiteralPath $Uf2)) {
        throw 'Bluetooth lab build completed without picoos-bluetooth-lab.uf2.'
    }
    $Hash = (Get-FileHash -LiteralPath $Uf2 -Algorithm SHA256).Hash
    Write-Output "PicoOS Bluetooth Lab UF2: $Uf2"
    Write-Output "SHA-256: $Hash"
}

Push-Location $ProjectRoot
try {
    switch ($Action) {
        'configure' { Configure-BluetoothLab }
        'build' { Build-BluetoothLab }
        'all' { Configure-BluetoothLab; Build-BluetoothLab }
        'clean' {
            if (Test-Path -LiteralPath $BuildDirectory) {
                $ResolvedBuild = (Resolve-Path -LiteralPath $BuildDirectory).Path
                $ResolvedRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
                if (-not $ResolvedBuild.StartsWith(
                    $ResolvedRoot + [IO.Path]::DirectorySeparatorChar,
                    [StringComparison]::OrdinalIgnoreCase)) {
                    throw "Refusing to remove a build directory outside the project: $ResolvedBuild"
                }
                Remove-Item -LiteralPath $ResolvedBuild -Recurse -Force
            }
        }
    }
}
finally {
    Pop-Location
}
