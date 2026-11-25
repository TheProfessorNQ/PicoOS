[CmdletBinding()]
param(
    [ValidateSet('configure', 'build', 'all', 'clean')]
    [string]$Action = 'all',

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$BuildDirectory = Join-Path $ProjectRoot 'build\w5500-lab-rp2040'
$PicoSdkPath = Join-Path $ProjectRoot '.deps\pico-sdk'
$ArmBin = Join-Path $ProjectRoot '.deps\arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi\bin'
$PicotoolPath = Join-Path $ProjectRoot '.deps\pico-tools'
$Python = Join-Path $ProjectRoot '.deps\python-build\python.exe'
. (Join-Path $PSScriptRoot 'visual-studio.ps1')
$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot

foreach ($RequiredPath in @(
    $CMake,
    $Ninja,
    (Join-Path $PicoSdkPath 'pico_sdk_init.cmake'),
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
$env:PICO_TOOLCHAIN_PATH = Split-Path -Parent $ArmBin
$env:PICOTOOL_FETCH_FROM_GIT_PATH = $PicotoolPath
$env:PATH = "$ArmBin;$env:PATH"

function Configure-W5500Lab {
    & $CMake `
        -S (Join-Path $ProjectRoot 'firmware') `
        -B $BuildDirectory `
        -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$Ninja" `
        "-DCMAKE_BUILD_TYPE=$Configuration" `
        -DPICO_BOARD=pico `
        -DPICO_PLATFORM=rp2040 `
        -DPICOOS_W5500_LAB_FIRMWARE=ON `
        "-DPICO_SDK_PATH=$PicoSdkPath" `
        "-DPICO_TOOLCHAIN_PATH=$env:PICO_TOOLCHAIN_PATH" `
        "-DPython3_EXECUTABLE=$Python"
    if ($LASTEXITCODE -ne 0) {
        throw "W5500 lab configure failed with exit code $LASTEXITCODE."
    }
}

function Build-W5500Lab {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDirectory 'CMakeCache.txt'))) {
        Configure-W5500Lab
    }
    & $CMake --build $BuildDirectory --target picoos-w5500-lab
    if ($LASTEXITCODE -ne 0) {
        throw "W5500 lab build failed with exit code $LASTEXITCODE."
    }
    $Uf2 = Join-Path $BuildDirectory 'picoos-w5500-lab.uf2'
    if (-not (Test-Path -LiteralPath $Uf2)) {
        throw 'W5500 lab build completed without picoos-w5500-lab.uf2.'
    }
    $Hash = (Get-FileHash -LiteralPath $Uf2 -Algorithm SHA256).Hash
    Write-Output "PicoOS RP2040 W5500 Lab UF2: $Uf2"
    Write-Output "SHA-256: $Hash"
}

Push-Location $ProjectRoot
try {
    switch ($Action) {
        'configure' { Configure-W5500Lab }
        'build' { Build-W5500Lab }
        'all' { Configure-W5500Lab; Build-W5500Lab }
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
