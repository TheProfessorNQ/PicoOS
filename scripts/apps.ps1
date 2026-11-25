[CmdletBinding()]
param(
    [ValidateSet('configure', 'build', 'all', 'clean')]
    [string]$Action = 'all',

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [ValidatePattern('^[a-z][a-z0-9-]{1,31}$')]
    [string]$Slug
)

$ErrorActionPreference = 'Stop'
if ($Slug -and $Action -eq 'clean') {
    throw 'The clean action applies to the shared build directory. Omit -Slug to clean it.'
}
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$AppBuildDirectory = Join-Path $ProjectRoot 'build\apps-pico2w'
$ArmBin = Join-Path $ProjectRoot '.deps\arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi\bin'
$HostPreset = if ($Configuration -eq 'Release') { 'host-release' } else { 'host-debug' }
$CappPack = Join-Path $ProjectRoot ("build\{0}\tools\capp-pack\capp-pack.exe" -f $HostPreset)
. (Join-Path $PSScriptRoot 'visual-studio.ps1')

$VisualStudioRoot = Find-CalcVisualStudioRoot
$CMake = Find-CalcCMake $VisualStudioRoot
$Ninja = Find-CalcNinja $VisualStudioRoot
$ArmCompiler = Join-Path $ArmBin 'arm-none-eabi-g++.exe'
$ArmCCompiler = Join-Path $ArmBin 'arm-none-eabi-gcc.exe'
$ArmCompilerCMake = $ArmCompiler.Replace('\', '/')
$ArmCCompilerCMake = $ArmCCompiler.Replace('\', '/')
$CappPackCMake = $CappPack.Replace('\', '/')
Import-CalcVisualStudioEnvironment $VisualStudioRoot

foreach ($RequiredPath in @($CMake, $Ninja, $ArmCompiler, $ArmCCompiler)) {
    if (-not (Test-Path -LiteralPath $RequiredPath)) {
        throw "Required dependency is missing: $RequiredPath`nRun .\scripts\bootstrap.ps1 first."
    }
}

function Ensure-HostPacker {
    if ($Slug) {
        if (!(Test-Path -LiteralPath (Join-Path $ProjectRoot "apps/$Slug/app.toml"))) {
            throw "No application manifest for $Slug."
        }
        $HostBuild = Join-Path $ProjectRoot "build/$HostPreset"
        if (!(Test-Path -LiteralPath "$HostBuild/CMakeCache.txt")) {
            & $CMake --preset $HostPreset "-DCMAKE_MAKE_PROGRAM=$Ninja"
            if ($LASTEXITCODE) { throw 'Host configure failed.' }
        }
        & $CMake --build $HostBuild --target capp-pack picoos-sim "picoos_$($Slug.Replace('-', '_'))"
        if ($LASTEXITCODE) { throw "Host app build failed: $Slug" }
        return
    }
    & (Join-Path $PSScriptRoot 'dev.ps1') build -Configuration $Configuration
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $CappPack)) {
        throw 'Host capp-pack build failed.'
    }
}

function Configure-Apps {
    Ensure-HostPacker
    & $CMake `
        -S (Join-Path $ProjectRoot 'apps\device') `
        -B $AppBuildDirectory `
        -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$Ninja" `
        "-DCMAKE_BUILD_TYPE=$Configuration" `
        -DCMAKE_SYSTEM_NAME=Generic `
        -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY `
        "-DCMAKE_C_COMPILER=$ArmCCompilerCMake" `
        "-DCMAKE_CXX_COMPILER=$ArmCompilerCMake" `
        "-DCAPP_PACK=$CappPackCMake"
    if ($LASTEXITCODE -ne 0) { throw "App configure failed with exit code $LASTEXITCODE." }
}

function Build-Apps {
    Ensure-HostPacker
    if (-not (Test-Path -LiteralPath (Join-Path $AppBuildDirectory 'CMakeCache.txt'))) {
        Configure-Apps
    }
    if ($Slug) { & $CMake --build $AppBuildDirectory --target "picoos_package_$Slug" }
    else { & $CMake --build $AppBuildDirectory }
    if ($LASTEXITCODE -ne 0) { throw "App build failed with exit code $LASTEXITCODE." }
    & (Join-Path $PSScriptRoot 'check-app-stack.ps1') -BuildDirectory $AppBuildDirectory -Slug $Slug

    $ExpectedPackages = @(Get-ChildItem -LiteralPath (Join-Path $ProjectRoot 'apps') -Directory |
        Where-Object { (!$Slug -or $_.Name -eq $Slug) -and (Test-Path -LiteralPath (Join-Path $_.FullName 'app.toml')) } |
        Sort-Object Name | ForEach-Object { $_.Name })
    if ($ExpectedPackages.Count -eq 0) { throw 'No application manifests were discovered.' }
    foreach ($PackageName in $ExpectedPackages) {
        $Package = Join-Path $AppBuildDirectory ("packages\{0}.capp" -f $PackageName)
        if (-not (Test-Path -LiteralPath $Package)) {
            throw "App build completed without the expected package: $Package"
        }
        & $CappPack validate $Package
        if ($LASTEXITCODE -ne 0) { throw "Built $PackageName package failed strict validation." }
        Write-Output ("Device package: {0} ({1} bytes)" -f $Package, (Get-Item -LiteralPath $Package).Length)
        & $CappPack budget $Package
        if ($LASTEXITCODE -ne 0) { throw "Could not report $PackageName resource budget." }
    }
}

Push-Location $ProjectRoot
try {
    switch ($Action) {
        'configure' { Configure-Apps }
        'build' { Build-Apps }
        'all' { Configure-Apps; Build-Apps }
        'clean' {
            if (Test-Path -LiteralPath $AppBuildDirectory) {
                $ResolvedBuild = (Resolve-Path -LiteralPath $AppBuildDirectory).Path
                $ResolvedRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
                if (-not $ResolvedBuild.StartsWith($ResolvedRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
                    throw "Refusing to remove an app build directory outside the project: $ResolvedBuild"
                }
                Remove-Item -LiteralPath $ResolvedBuild -Recurse -Force
            }
        }
    }
}
finally {
    Pop-Location
}
