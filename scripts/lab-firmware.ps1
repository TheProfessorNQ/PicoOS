[CmdletBinding()]
param(
    [ValidateSet('configure', 'build', 'all', 'clean')]
    [string]$Action = 'all',

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [switch]$Ssh
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Lock = Get-Content -LiteralPath (Join-Path $ProjectRoot 'dependencies.lock.json') -Raw |
    ConvertFrom-Json
$BuildDirectory = Join-Path $ProjectRoot $(if ($Ssh) { 'build\lab-pico2w-ssh' } else { 'build\lab-pico2w' })
$PicoSdkPath = Join-Path $ProjectRoot '.deps\pico-sdk'
$ArmBin = Join-Path $ProjectRoot '.deps\arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi\bin'
$PicotoolPath = Join-Path $ProjectRoot '.deps\pico-tools'
$Python = Join-Path $ProjectRoot '.deps\python-build\python.exe'
$LibSsh2Path = Join-Path $ProjectRoot $Lock.local_dependencies.libssh2.install_directory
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
if ($Ssh -and -not (Test-Path -LiteralPath (Join-Path $LibSsh2Path 'include\libssh2.h'))) {
    throw "Pinned libssh2 is missing: $LibSsh2Path`nRun .\scripts\bootstrap.ps1 first."
}

Import-CalcVisualStudioEnvironment $VisualStudioRoot
$env:PICO_SDK_PATH = $PicoSdkPath
$env:PICO_TOOLCHAIN_PATH = Split-Path -Parent $ArmBin
$env:PICOTOOL_FETCH_FROM_GIT_PATH = $PicotoolPath
$env:PATH = "$ArmBin;$env:PATH"

function Configure-LabFirmware {
    & $CMake `
        -S (Join-Path $ProjectRoot 'firmware') `
        -B $BuildDirectory `
        -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$Ninja" `
        "-DCMAKE_BUILD_TYPE=$Configuration" `
        -DPICO_BOARD=pico2_w `
        -DPICO_PLATFORM=rp2350-arm-s `
        -DPICOOS_LAB_FIRMWARE=ON `
        "-DPICOOS_LAB_SSH=$($Ssh.IsPresent.ToString().ToUpperInvariant())" `
        "-DLIBSSH2_PATH=$LibSsh2Path" `
        "-DPICO_SDK_PATH=$PicoSdkPath" `
        "-DPICO_TOOLCHAIN_PATH=$env:PICO_TOOLCHAIN_PATH" `
        "-DPython3_EXECUTABLE=$Python"
    if ($LASTEXITCODE -ne 0) { throw "Lab firmware configure failed with exit code $LASTEXITCODE." }
}

function Build-LabFirmware {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDirectory 'CMakeCache.txt'))) {
        Configure-LabFirmware
    }
    & $CMake --build $BuildDirectory --target picoos-lab
    if ($LASTEXITCODE -ne 0) { throw "Lab firmware build failed with exit code $LASTEXITCODE." }
    $Uf2 = Join-Path $BuildDirectory 'picoos-lab.uf2'
    if (-not (Test-Path -LiteralPath $Uf2)) {
        throw 'Lab firmware build completed without picoos-lab.uf2.'
    }
    $Hash = (Get-FileHash -LiteralPath $Uf2 -Algorithm SHA256).Hash
    Write-Output "PicoOS Lab UF2: $Uf2"
    Write-Output "SHA-256: $Hash"
}

Push-Location $ProjectRoot
try {
    switch ($Action) {
        'configure' { Configure-LabFirmware }
        'build' { Build-LabFirmware }
        'all' { Configure-LabFirmware; Build-LabFirmware }
        'clean' {
            if (Test-Path -LiteralPath $BuildDirectory) {
                $ResolvedBuild = (Resolve-Path -LiteralPath $BuildDirectory).Path
                $ResolvedRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
                if (-not $ResolvedBuild.StartsWith($ResolvedRoot + [IO.Path]::DirectorySeparatorChar,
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
