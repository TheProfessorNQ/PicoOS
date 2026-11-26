[CmdletBinding()]
param([Parameter(Mandatory)][string]$Package,
      [string]$RecoveryBuild='build/firmware-pico2w-validation-storage-capture-controller-update-bluetooth-data-ota')
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'visual-studio.ps1')
$vs=Find-CalcVisualStudioRoot
Import-CalcVisualStudioEnvironment $vs
$cmake=Find-CalcCMake $vs
$ninja=Find-CalcNinja $vs
$directory='build/ota-recovery-tests'
& $cmake -S tests/ota -B $directory -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DRECOVERY_BUILD=$((Resolve-Path $RecoveryBuild).Path)" -DCMAKE_BUILD_TYPE=Release
if($LASTEXITCODE){throw 'Recovery test configuration failed'}
& $cmake --build $directory
if($LASTEXITCODE){throw 'Recovery test build failed'}
& "$directory/ota-test.exe" $Package
if($LASTEXITCODE){throw 'Recovery test failed'}
