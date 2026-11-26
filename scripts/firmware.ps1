[CmdletBinding()]
param(
    [ValidateSet('configure', 'build', 'all', 'clean')]
    [string]$Action = 'all',

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [ValidateSet('pico2w', 'pico-plus2w')]
    [string]$Target = 'pico2w',

    [string]$Stage2FixtureHeader = '',
    [switch]$RecoveryValidation,
    [ValidateSet('none', 'storage', 'printing', 'file-exchange', 'combined', 'psram', 'shared-psram', 'wired')]
    [string]$ValidationFeatures = 'none',
    [ValidateRange(0, 5)]
    [int]$KeyboardProbeFailures = 0,
    [ValidateRange(0, 9)]
    [int]$StorageProbeFailures = 0,
    [switch]$RemoteUiTest,
    [switch]$ScreenCapture,
    [switch]$ControllerUpdate,
    [switch]$Ota,
    [switch]$BluetoothData
)

$ErrorActionPreference = 'Stop'
$ValidationFeatures = $ValidationFeatures.ToLowerInvariant()
if ($ScreenCapture -and $Target -ne 'pico2w') {throw 'Screen capture is supported on the active standard target only.'}
if ($ControllerUpdate -or $BluetoothData) {
    $ControllerProfile = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../firmware/profiles/everyday.hpp')).Path
    if ($Target -ne 'pico2w' -or $RecoveryValidation -or $RemoteUiTest -or $KeyboardProbeFailures -ne 0 -or $StorageProbeFailures -ne 0 -or $ValidationFeatures -ne 'storage' -or
        -not $Stage2FixtureHeader -or (Resolve-Path -LiteralPath $Stage2FixtureHeader).Path -ne $ControllerProfile) {
        throw 'Controller maintenance requires the standard everyday storage profile, without fault or remote-input modes.'
    }
}
if ($RemoteUiTest -and ($ValidationFeatures -notin @('storage', 'file-exchange', 'wired') -or $Target -ne 'pico2w' -or -not $Stage2FixtureHeader)) {
    throw 'Remote UI requires restricted standard-board storage, file-exchange or wired validation and exact fixture admission.'
}
if ($KeyboardProbeFailures -ne 0 -and ($ValidationFeatures -ne 'storage' -or $Target -ne 'pico2w')) {
    throw 'Keyboard probe injection requires restricted standard-board storage validation.'
}
if ($StorageProbeFailures -ne 0 -and ($ValidationFeatures -ne 'storage' -or $Target -ne 'pico2w')) {
    throw 'SD probe injection requires restricted standard-board storage validation.'
}
if ($ValidationFeatures -ne 'none' -and
    (-not $Stage2FixtureHeader -or $RecoveryValidation -or $Target -ne 'pico2w')) {
    throw 'Feature validation requires an exact fixture header, the standard Pico 2 W, and no recovery-fault mode.'
}
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$TargetSettings = switch ($Target) {
    'pico2w' {
        @{
            PicoBoard = 'pico2_w'
            BuildDirectory = 'build\firmware-pico2w'
            DisplayName = 'Raspberry Pi Pico 2 W'
        }
    }
    'pico-plus2w' {
        @{
            PicoBoard = 'pimoroni_pico_plus2_w_rp2350'
            BuildDirectory = 'build\firmware-pico-plus2w'
            DisplayName = 'Pimoroni Pico Plus 2 W'
        }
    }
}
$BuildDirectory = Join-Path $ProjectRoot $TargetSettings.BuildDirectory
if ($Stage2FixtureHeader) {
    $Stage2FixtureHeader = (Resolve-Path -LiteralPath $Stage2FixtureHeader).Path
    $BuildDirectory += if ($ValidationFeatures -ne 'none') { "-validation-$ValidationFeatures" }
                       elseif ($RecoveryValidation) { '-recovery-validation' } else { '-stage2' }
} elseif ($RecoveryValidation) {
    throw 'The recovery image needs its own fixture allowlist.'
}
if ($KeyboardProbeFailures -ne 0) { $BuildDirectory += "-keyboard-retry$KeyboardProbeFailures" }
if ($StorageProbeFailures -ne 0) { $BuildDirectory += "-sd-retry$StorageProbeFailures" }
if ($RemoteUiTest) { $BuildDirectory += '-remote-ui' }
elseif ($ScreenCapture) { $BuildDirectory += '-capture' }
if ($ControllerUpdate) { $BuildDirectory += '-controller-update' }
if ($BluetoothData) { $BuildDirectory += '-bluetooth-data' }
if ($Ota) {
    if ($Target -ne "pico2w") { throw "OTA targets the standard Pico 2 W." }
    $BuildDirectory += "-ota"
}
$PicoSdkPath = Join-Path $ProjectRoot '.deps\pico-sdk'
$ArmBin = Join-Path $ProjectRoot '.deps\arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi\bin'
$PicotoolPath = Join-Path $ProjectRoot '.deps\pico-tools'
$Python = Join-Path $ProjectRoot '.deps\python-build\python.exe'
$FreeRtosPath = Join-Path $ProjectRoot '.deps\FreeRTOS-Kernel-V11.3.2'
$LibSmb2Path = Join-Path $ProjectRoot '.deps\libsmb2-6.3'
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
    $Python,
    (Join-Path $FreeRtosPath 'include\FreeRTOS.h'),
    (Join-Path $LibSmb2Path 'include\smb2\smb2.h')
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

function Configure-Firmware {
    & $CMake `
        -S (Join-Path $ProjectRoot 'firmware') `
        -B $BuildDirectory `
        -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$Ninja" `
        "-DCMAKE_BUILD_TYPE=$Configuration" `
        "-DPICO_BOARD=$($TargetSettings.PicoBoard)" `
        -DPICO_PLATFORM=rp2350-arm-s `
        "-DPICO_SDK_PATH=$PicoSdkPath" `
        "-DPICO_TOOLCHAIN_PATH=$env:PICO_TOOLCHAIN_PATH" `
        "-DPython3_EXECUTABLE=$Python" `
        "-DFREERTOS_KERNEL_PATH=$FreeRtosPath" `
        "-DLIBSMB2_PATH=$LibSmb2Path" `
        "-DPICOOS_STAGE2_FIXTURE_HEADER=$Stage2FixtureHeader" `
        "-DPICOOS_VALIDATION_FEATURES=$ValidationFeatures" `
        "-DPICOOS_KEYBOARD_PROBE_FAILURES=$KeyboardProbeFailures" `
        "-DPICOOS_STORAGE_PROBE_FAILURES=$StorageProbeFailures" `
        "-DPICOOS_REMOTE_UI_TEST=$($RemoteUiTest.IsPresent)" `
        "-DPICOOS_OTA=$($Ota.IsPresent)" `
        "-DPICOOS_SCREEN_CAPTURE=$($ScreenCapture.IsPresent)" `
        "-DPICOOS_CONTROLLER_UPDATE=$($ControllerUpdate.IsPresent)" `
        "-DPICOOS_BLUETOOTH_DATA_VALIDATION=$($BluetoothData.IsPresent)"
    if ($LASTEXITCODE -ne 0) { throw "Firmware configure failed with exit code $LASTEXITCODE." }
}

function Build-Firmware {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDirectory 'CMakeCache.txt'))) {
        Configure-Firmware
    }
    & $CMake --build $BuildDirectory
    if ($LASTEXITCODE -ne 0) { throw "Firmware build failed with exit code $LASTEXITCODE." }
    & (Join-Path $PSScriptRoot 'check-firmware-stack.ps1') -BuildDirectory $BuildDirectory
    & (Join-Path $PSScriptRoot 'check-usb-descriptors.ps1') -BuildDirectory $BuildDirectory
    & (Join-Path $PSScriptRoot 'check-flash-safety.ps1') `
        -ElfPath (Join-Path $BuildDirectory 'picoos.elf') `
        -Objdump (Join-Path $ArmBin 'arm-none-eabi-objdump.exe')
    & (Join-Path $PSScriptRoot 'check-libc-memory.ps1') `
        -ElfPath (Join-Path $BuildDirectory 'picoos.elf') `
        -Objdump (Join-Path $ArmBin 'arm-none-eabi-objdump.exe')

    # libc allocations serve SMB and temporary printer discovery separately
    # from the fixed FreeRTOS heap. A link that barely fits is not sufficient.
    $MapText = Get-Content -LiteralPath (Join-Path $BuildDirectory 'picoos.elf.map') -Raw
    # The two LCD row buffers use the lower scratch banks. Keep both SDK boot /
    # exception stacks intact; the SDK's normal RAM assertion omits this check.
    foreach ($Bank in @(@('x', '__StackOneBottom'), @('y', '__StackBottom'))) {
        $EndSymbol = '__scratch_' + $Bank[0] + '_end__'
        $ScratchEnd = [regex]::Match($MapText, '(?m)^\s+0x([0-9a-fA-F]+)\s+' + $EndSymbol + '\s+=')
        $StackBottom = [regex]::Match($MapText, '(?m)^\s+0x([0-9a-fA-F]+)\s+' + $Bank[1] + '\s+=')
        if (-not $ScratchEnd.Success -or -not $StackBottom.Success) { throw 'Missing scratch-bank stack boundaries.' }
        $Gap = [Convert]::ToInt64($StackBottom.Groups[1].Value, 16) - [Convert]::ToInt64($ScratchEnd.Groups[1].Value, 16)
        if ($Gap -lt 0) { throw "Scratch $($Bank[0]) data overlaps its SDK stack." }
        Write-Output "Scratch $($Bank[0]): $Gap bytes remain before reserved SDK stack"
    }
    $RamEnd = [regex]::Match($MapText, '(?m)^\s+0x([0-9a-fA-F]+)\s+__StackLimit\s+=')
    $StaticEnd = [regex]::Match($MapText, '(?m)^\s+0x([0-9a-fA-F]+)\s+__end__\s+=')
    if (-not $RamEnd.Success -or -not $StaticEnd.Success) {
        throw 'Cannot determine resident libc allocation headroom from the linker map.'
    }
    $LibcHeadroom = [Convert]::ToInt64($RamEnd.Groups[1].Value, 16) -
                    [Convert]::ToInt64($StaticEnd.Groups[1].Value, 16)
    if ($LibcHeadroom -lt 48KB) {
        throw "Resident libc headroom is $LibcHeadroom bytes; at least 48 KiB is required before runtime validation."
    }
    Write-Output "Resident libc headroom: $LibcHeadroom bytes (runtime high-water testing still required)"

    $Binary = Join-Path $BuildDirectory 'picoos.bin'
    $Uf2 = Join-Path $BuildDirectory 'picoos.uf2'
    # Layout 4: user-authorized 1.5 MiB total OS reservation. 1408 KiB
    # executable, 64 KiB journal, 8 KiB bonds, remaining space reserved.
    # INSTALLATION requires a full old-flash backup and saved pin inventory;
    # rebuild/reinstall pins from SD. See docs/FLASH_LAYOUT_UPGRADE.md.
    $ShellFlashLimit = 1408KB
    $ShellEngineeringBudget = 1392KB
    if (-not (Test-Path -LiteralPath $Binary) -or -not (Test-Path -LiteralPath $Uf2)) {
        throw 'Firmware build completed without the expected BIN and UF2 outputs.'
    }
    $BinarySize = (Get-Item -LiteralPath $Binary).Length
    if ($Ota) { $BinarySize += 64KB }
    if ($BinarySize -gt $ShellFlashLimit) {
        throw "Resident firmware is $BinarySize bytes and overlaps the app-allocation metadata at 1,408 KiB."
    }
    if ($BinarySize -gt $ShellEngineeringBudget) {
        throw "Resident firmware is $BinarySize bytes and exceeds this profile's $ShellEngineeringBudget byte engineering budget."
    }
    Write-Output ("Resident flash: {0} / {1} engineering bytes ({2} hard boundary)" -f `
        $BinarySize, $ShellEngineeringBudget, $ShellFlashLimit)
    Write-Output ("Firmware target: {0} ({1})" -f $TargetSettings.DisplayName, $Target)
}

Push-Location $ProjectRoot
try {
    switch ($Action) {
        'configure' { Configure-Firmware }
        'build' { Build-Firmware }
        'all' { Configure-Firmware; Build-Firmware }
        'clean' {
            if (Test-Path -LiteralPath $BuildDirectory) {
                $ResolvedBuild = (Resolve-Path -LiteralPath $BuildDirectory).Path
                $ResolvedRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
                if (-not $ResolvedBuild.StartsWith($ResolvedRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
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
