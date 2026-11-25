[CmdletBinding()]
param(
    [ValidateSet('configure', 'build', 'test', 'all', 'clean', 'doctor', 'simulate')]
    [string]$Action = 'all',

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Preset = if ($Configuration -eq 'Release') { 'host-release' } else { 'host-debug' }
$BuildDirectory = Join-Path $ProjectRoot ("build\{0}" -f $Preset)
. (Join-Path $PSScriptRoot 'visual-studio.ps1')

function Invoke-Configure([string]$CMake, [string]$Ninja) {
    & $CMake --preset $Preset "-DCMAKE_MAKE_PROGRAM=$Ninja"
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }
}

function Invoke-Build([string]$CMake, [string]$Ninja) {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDirectory 'CMakeCache.txt'))) {
        Invoke-Configure $CMake $Ninja
    }
    & $CMake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }
}

function Invoke-Tests([string]$CMake, [string]$Ninja) {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDirectory 'CMakeCache.txt'))) {
        Invoke-Configure $CMake $Ninja
    }
    & $CMake --build $BuildDirectory --target calc_tests
    if ($LASTEXITCODE -ne 0) { throw "Test build failed with exit code $LASTEXITCODE." }
    & $CMake --build $BuildDirectory --target test
    if ($LASTEXITCODE -ne 0) { throw "Tests failed with exit code $LASTEXITCODE." }
}

function Show-Doctor([string]$CMake, [string]$Ninja) {
    Write-Output "Project root: $ProjectRoot"
    Write-Output "CMake:       $CMake"
    & $CMake --version | Select-Object -First 1
    Write-Output "Ninja:       $Ninja"
    & $Ninja --version

    $LocalArmBin = Join-Path $ProjectRoot '.deps\arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi\bin'
    if (Test-Path -LiteralPath $LocalArmBin) {
        $env:PATH = "$LocalArmBin;$env:PATH"
    }

    foreach ($Tool in 'git', 'cl', 'arm-none-eabi-gcc', 'arm-none-eabi-g++') {
        $Command = Get-Command $Tool -ErrorAction SilentlyContinue
        if ($Command) {
            Write-Output ("{0,-16} {1}" -f ($Tool + ':'), $Command.Source)
        } else {
            Write-Output ("{0,-16} MISSING" -f ($Tool + ':'))
        }
    }

    $SdkPath = if ($env:PICO_SDK_PATH) { $env:PICO_SDK_PATH } else { Join-Path $ProjectRoot '.deps\pico-sdk' }
    Write-Output ("{0,-16} {1}" -f 'Pico SDK:', $(if (Test-Path -LiteralPath $SdkPath) { $SdkPath } else { 'MISSING' }))
    $Picotool = Join-Path $ProjectRoot '.deps\pico-tools\picotool\picotool.exe'
    Write-Output ("{0,-16} {1}" -f 'picotool:', $(if (Test-Path -LiteralPath $Picotool) { $Picotool } else { 'MISSING' }))
    $BuildPython = Join-Path $ProjectRoot '.deps\python-build\python.exe'
    Write-Output ("{0,-16} {1}" -f 'Build Python:', $(if (Test-Path -LiteralPath $BuildPython) { $BuildPython } else { 'MISSING' }))
    $FreeRtos = Join-Path $ProjectRoot '.deps\FreeRTOS-Kernel-V11.3.2\include\FreeRTOS.h'
    Write-Output ("{0,-16} {1}" -f 'FreeRTOS:', $(if (Test-Path -LiteralPath $FreeRtos) { Split-Path -Parent (Split-Path -Parent $FreeRtos) } else { 'MISSING' }))
    $LibSmb2Root = Join-Path $ProjectRoot '.deps\libsmb2-6.3'
    $LibSmb2Header = Join-Path $LibSmb2Root 'include\smb2\libsmb2.h'
    Write-Output ("{0,-16} {1}" -f 'libsmb2:', $(if (Test-Path -LiteralPath $LibSmb2Header) { $LibSmb2Root } else { 'MISSING' }))
    $ArduinoCli = Join-Path $ProjectRoot '.deps\arduino-cli-1.5.1\arduino-cli.exe'
    Write-Output ("{0,-16} {1}" -f 'Arduino CLI:', $(if (Test-Path -LiteralPath $ArduinoCli) { $ArduinoCli } else { 'MISSING' }))
    $Stm32Core = Join-Path $ProjectRoot '.deps\arduino-data\packages\STMicroelectronics\hardware\stm32\2.10.0\platform.txt'
    Write-Output ("{0,-16} {1}" -f 'STM32 core:', $(if (Test-Path -LiteralPath $Stm32Core) { Split-Path -Parent $Stm32Core } else { 'MISSING' }))
    $Stm32Xpowers = Join-Path $ProjectRoot '.deps\XPowersLib-stm32f103r8t6\src\XPowersLib.h'
    Write-Output ("{0,-16} {1}" -f 'STM32 XPowers:', $(if (Test-Path -LiteralPath $Stm32Xpowers) { Split-Path -Parent (Split-Path -Parent $Stm32Xpowers) } else { 'MISSING' }))
}

$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot
Import-CalcVisualStudioEnvironment $VisualStudioRoot
Push-Location $ProjectRoot
try {
    switch ($Action) {
        'configure' { Invoke-Configure $CMake $Ninja }
        'build'     { Invoke-Build $CMake $Ninja }
        'test'      { Invoke-Tests $CMake $Ninja }
        'all'       { Invoke-Configure $CMake $Ninja; Invoke-Build $CMake $Ninja; Invoke-Tests $CMake $Ninja }
        'doctor'    { Show-Doctor $CMake $Ninja }
        'simulate' {
            Invoke-Build $CMake $Ninja
            & (Join-Path $PSScriptRoot 'apps.ps1') build -Configuration $Configuration
            if ($LASTEXITCODE -ne 0) { throw "App package build failed with exit code $LASTEXITCODE." }
            $Simulator = Join-Path $BuildDirectory 'simulator\picoos-sim.exe'
            $AppPackages = Join-Path $ProjectRoot 'build\apps-pico2w\packages'
            $DataRoot = Join-Path $ProjectRoot 'build\sim-data\launcher'
            $ExportRoot = Join-Path $ProjectRoot 'build\sim-data\network-share'
            if (-not (Test-Path -LiteralPath $Simulator)) {
                throw "Simulator executable not found: $Simulator"
            }
            if (-not (Test-Path -LiteralPath $AppPackages)) {
                throw "App package directory not found: $AppPackages"
            }
            & $Simulator --apps $AppPackages --data-root $DataRoot --export-root $ExportRoot
            if ($LASTEXITCODE -ne 0) { throw "Simulator failed with exit code $LASTEXITCODE." }
        }
        'clean' {
            foreach ($Directory in @(
                (Join-Path $ProjectRoot 'build\host-vs2022'),
                (Join-Path $ProjectRoot 'build\host-debug'),
                (Join-Path $ProjectRoot 'build\host-release')
            )) {
                if (Test-Path -LiteralPath $Directory) {
                    $ResolvedBuild = (Resolve-Path -LiteralPath $Directory).Path
                    $ResolvedRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
                    if (-not $ResolvedBuild.StartsWith($ResolvedRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
                        throw "Refusing to remove a build directory outside the project: $ResolvedBuild"
                    }
                    Remove-Item -LiteralPath $ResolvedBuild -Recurse -Force
                }
            }
        }
    }
}
finally {
    Pop-Location
}
