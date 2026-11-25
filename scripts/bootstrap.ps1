#requires -Version 7.4
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Dependencies = Join-Path $ProjectRoot '.deps'
$Downloads = Join-Path $ProjectRoot '.downloads'
$LockPath = Join-Path $ProjectRoot 'dependencies.lock.json'

if (-not (Test-Path -LiteralPath $LockPath)) {
    throw "Dependency lock is missing: $LockPath"
}
$Lock = Get-Content -LiteralPath $LockPath -Raw | ConvertFrom-Json
$PicoDependency = $Lock.local_dependencies.pico_sdk
$BtstackDependency = $Lock.local_dependencies.btstack
$ArmDependency = $Lock.local_dependencies.arm_gnu_toolchain
$PicotoolDependency = $Lock.local_dependencies.picotool
$PythonDependency = $Lock.local_dependencies.python_build_tool
$ArduinoCliDependency = $Lock.local_dependencies.arduino_cli
$Stm32CoreDependency = $Lock.local_dependencies.stm32_arduino_core
$Stm32XpowersDependency = $Lock.local_dependencies.stm32_xpowers
$FreeRtosDependency = $Lock.local_dependencies.freertos_kernel
$LibSmb2Dependency = $Lock.local_dependencies.libsmb2
$LibSsh2Dependency = $Lock.local_dependencies.libssh2
$ClockworkDependency = $Lock.reference_dependencies.clockworkpi_picocalc_hardware

$PicoSdkVersion = $PicoDependency.version
$PicoSdkPath = Join-Path $ProjectRoot $PicoDependency.install_directory
$BtstackPath = Join-Path $ProjectRoot $BtstackDependency.install_directory
$ArmToolchainVersion = $ArmDependency.version
$ArmToolchainPath = Join-Path $ProjectRoot $ArmDependency.install_directory
$ArmArchive = Join-Path $Downloads ([IO.Path]::GetFileName($ArmDependency.archive_url))
$ArmArchiveUrl = $ArmDependency.archive_url
$PicotoolPath = Join-Path $ProjectRoot $PicotoolDependency.install_directory
$PicotoolArchive = Join-Path $Downloads ([IO.Path]::GetFileName($PicotoolDependency.archive_url))
$PythonPath = Join-Path $ProjectRoot $PythonDependency.install_directory
$PythonArchive = Join-Path $Downloads ([IO.Path]::GetFileName($PythonDependency.archive_url))
$ArduinoCliPath = Join-Path $ProjectRoot $ArduinoCliDependency.install_directory
$ArduinoCliArchive = Join-Path $Downloads ([IO.Path]::GetFileName($ArduinoCliDependency.archive_url))
$ArduinoCliExe = Join-Path $ArduinoCliPath 'arduino-cli.exe'
$ArduinoConfigPath = Join-Path $ProjectRoot $ArduinoCliDependency.config_file
$ArduinoDataPath = Join-Path $ProjectRoot $ArduinoCliDependency.data_directory
$ArduinoUserPath = Join-Path $ProjectRoot $ArduinoCliDependency.user_directory
$ArduinoDownloadsPath = Join-Path $ProjectRoot $ArduinoCliDependency.downloads_directory
$Stm32XpowersPath = Join-Path $ProjectRoot $Stm32XpowersDependency.install_directory
$Stm32CorePath = Join-Path $ArduinoDataPath "packages\STMicroelectronics\hardware\stm32\$($Stm32CoreDependency.version)"
$FreeRtosPath = Join-Path $ProjectRoot $FreeRtosDependency.install_directory
$LibSmb2Path = Join-Path $ProjectRoot $LibSmb2Dependency.install_directory
$LibSsh2Path = Join-Path $ProjectRoot $LibSsh2Dependency.install_directory
$LibSsh2Archive = Join-Path $Downloads "libssh2-$($LibSsh2Dependency.commit).zip"
$ClockworkPath = Join-Path $ProjectRoot $ClockworkDependency.install_directory
$ClockworkArchive = Join-Path $Downloads "clockworkpi-picocalc-$($ClockworkDependency.commit).zip"

New-Item -ItemType Directory -Force -Path $Dependencies, $Downloads | Out-Null
$Git = (Get-Command git -ErrorAction Stop).Source

function Install-PinnedGitDependency($Dependency, [string]$Path, [string]$Label) {
    if (-not (Test-Path -LiteralPath (Join-Path $Path '.git'))) {
        Write-Output "Cloning $Label $($Dependency.version)..."
        & $Git clone --branch $Dependency.ref --depth 1 $Dependency.repository $Path
        if ($LASTEXITCODE -ne 0) {
            throw "$Label clone failed with exit code $LASTEXITCODE."
        }
    } else {
        Write-Output "$Label already present: $Path"
    }

    $CommitOutput = & $Git -c "safe.directory=$Path" -C $Path rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or -not $CommitOutput) {
        throw "Could not determine the installed $Label commit."
    }
    $ActualCommit = ($CommitOutput | Select-Object -Last 1).Trim()
    if ($ActualCommit -ne $Dependency.commit) {
        throw "$Label commit mismatch. Expected $($Dependency.commit), found $ActualCommit."
    }
}

if (-not (Test-Path -LiteralPath (Join-Path $PicoSdkPath 'pico_sdk_init.cmake'))) {
    Write-Output "Cloning Pico SDK $PicoSdkVersion..."
    & $Git clone --branch $PicoSdkVersion --depth 1 --recurse-submodules --shallow-submodules https://github.com/raspberrypi/pico-sdk.git $PicoSdkPath
    if ($LASTEXITCODE -ne 0) {
        throw "Pico SDK clone failed with exit code $LASTEXITCODE."
    }
} else {
    Write-Output "Pico SDK already present: $PicoSdkPath"
}

$PicoCommitOutput = & $Git -c "safe.directory=$PicoSdkPath" -C $PicoSdkPath rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or -not $PicoCommitOutput) {
    throw 'Could not determine the installed Pico SDK commit.'
}
$ActualPicoCommit = ($PicoCommitOutput | Select-Object -Last 1).Trim()
if ($ActualPicoCommit -ne $PicoDependency.commit) {
    throw "Pico SDK commit mismatch. Expected $($PicoDependency.commit), found $ActualPicoCommit."
}

$BtstackCommitOutput = & $Git -C $BtstackPath rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or -not $BtstackCommitOutput) {
    throw 'Could not determine the installed Pico SDK BTstack submodule commit.'
}
$ActualBtstackCommit = ($BtstackCommitOutput | Select-Object -Last 1).Trim()
if ($ActualBtstackCommit -ne $BtstackDependency.commit) {
    throw "BTstack submodule commit mismatch. Expected $($BtstackDependency.commit), found $ActualBtstackCommit."
}

Install-PinnedGitDependency $FreeRtosDependency $FreeRtosPath 'FreeRTOS Kernel'
$FreeRtosPortPath = Join-Path $FreeRtosPath $FreeRtosDependency.required_submodule
if (-not (Test-Path -LiteralPath (Join-Path $FreeRtosPortPath '.git'))) {
    Write-Output 'Initializing the pinned FreeRTOS RP2350 community port...'
    & $Git -c "safe.directory=$FreeRtosPath" -C $FreeRtosPath submodule update --init --depth 1 $FreeRtosDependency.required_submodule
    if ($LASTEXITCODE -ne 0) {
        throw "FreeRTOS community port initialization failed with exit code $LASTEXITCODE."
    }
}
$FreeRtosPortCommitOutput = & $Git -C $FreeRtosPortPath rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or -not $FreeRtosPortCommitOutput) {
    throw 'Could not determine the installed FreeRTOS community port commit.'
}
$ActualFreeRtosPortCommit = ($FreeRtosPortCommitOutput | Select-Object -Last 1).Trim()
if ($ActualFreeRtosPortCommit -ne $FreeRtosDependency.required_submodule_commit) {
    throw "FreeRTOS community port commit mismatch. Expected $($FreeRtosDependency.required_submodule_commit), found $ActualFreeRtosPortCommit."
}

Install-PinnedGitDependency $LibSmb2Dependency $LibSmb2Path 'libsmb2'
Install-PinnedGitDependency $Stm32XpowersDependency $Stm32XpowersPath 'STM32 XPowersLib fork'

if (-not (Test-Path -LiteralPath (Join-Path $LibSsh2Path 'include\libssh2.h'))) {
    if (-not (Test-Path -LiteralPath $LibSsh2Archive)) {
        Write-Output "Downloading pinned libssh2 source $($LibSsh2Dependency.commit)..."
        Invoke-WebRequest -Uri $LibSsh2Dependency.archive_url -OutFile $LibSsh2Archive
    } else {
        Write-Output "Using existing libssh2 source archive: $LibSsh2Archive"
    }
    $ActualLibSsh2Hash = (Get-FileHash -LiteralPath $LibSsh2Archive -Algorithm SHA256).Hash
    if ($ActualLibSsh2Hash -ne $LibSsh2Dependency.archive_sha256) {
        throw "libssh2 archive checksum mismatch. Expected $($LibSsh2Dependency.archive_sha256), found $ActualLibSsh2Hash."
    }
    Write-Output 'Extracting pinned libssh2 source...'
    Expand-Archive -LiteralPath $LibSsh2Archive -DestinationPath $Dependencies -Force
} else {
    Write-Output "Pinned libssh2 source already present: $LibSsh2Path"
}

if (-not (Test-Path -LiteralPath (Join-Path $ClockworkPath 'Code\picocalc_keyboard\picocalc_keyboard.ino'))) {
    if (-not (Test-Path -LiteralPath $ClockworkArchive)) {
        Write-Output "Downloading pinned ClockworkPi PicoCalc source $($ClockworkDependency.commit)..."
        Invoke-WebRequest -Uri $ClockworkDependency.archive_url -OutFile $ClockworkArchive
    } else {
        Write-Output "Using existing ClockworkPi source archive: $ClockworkArchive"
    }
    $ActualClockworkHash = (Get-FileHash -LiteralPath $ClockworkArchive -Algorithm SHA256).Hash
    if ($ActualClockworkHash -ne $ClockworkDependency.archive_sha256) {
        throw "ClockworkPi archive checksum mismatch. Expected $($ClockworkDependency.archive_sha256), found $ActualClockworkHash."
    }
    Write-Output 'Extracting pinned ClockworkPi source...'
    Expand-Archive -LiteralPath $ClockworkArchive -DestinationPath $Dependencies -Force
} else {
    Write-Output "Pinned ClockworkPi source already present: $ClockworkPath"
}

if (-not (Test-Path -LiteralPath (Join-Path $ArmToolchainPath 'bin\arm-none-eabi-gcc.exe'))) {
    if (-not (Test-Path -LiteralPath $ArmArchive)) {
        Write-Output "Downloading Arm GNU Toolchain $ArmToolchainVersion..."
        Invoke-WebRequest -Uri $ArmArchiveUrl -OutFile $ArmArchive
    } else {
        Write-Output "Using existing toolchain archive: $ArmArchive"
    }

    $ActualHash = (Get-FileHash -LiteralPath $ArmArchive -Algorithm SHA256).Hash
    if ($ActualHash -ne $ArmDependency.archive_sha256) {
        throw "Arm toolchain archive checksum mismatch. Expected $($ArmDependency.archive_sha256), found $ActualHash."
    }

    Write-Output 'Extracting Arm GNU Toolchain...'
    New-Item -ItemType Directory -Force -Path $ArmToolchainPath | Out-Null
    Expand-Archive -LiteralPath $ArmArchive -DestinationPath $ArmToolchainPath -Force
} else {
    Write-Output "Arm GNU Toolchain already present: $ArmToolchainPath"
}

if (-not (Test-Path -LiteralPath (Join-Path $PicotoolPath 'picotool\picotool.exe'))) {
    if (-not (Test-Path -LiteralPath $PicotoolArchive)) {
        Write-Output "Downloading picotool $($PicotoolDependency.version)..."
        Invoke-WebRequest -Uri $PicotoolDependency.archive_url -OutFile $PicotoolArchive
    } else {
        Write-Output "Using existing picotool archive: $PicotoolArchive"
    }

    $ActualPicotoolHash = (Get-FileHash -LiteralPath $PicotoolArchive -Algorithm SHA256).Hash
    if ($ActualPicotoolHash -ne $PicotoolDependency.archive_sha256) {
        throw "picotool archive checksum mismatch. Expected $($PicotoolDependency.archive_sha256), found $ActualPicotoolHash."
    }

    Write-Output 'Extracting picotool...'
    New-Item -ItemType Directory -Force -Path $PicotoolPath | Out-Null
    Expand-Archive -LiteralPath $PicotoolArchive -DestinationPath $PicotoolPath -Force
} else {
    Write-Output "picotool already present: $PicotoolPath"
}

if (-not (Test-Path -LiteralPath (Join-Path $PythonPath 'python.exe'))) {
    if (-not (Test-Path -LiteralPath $PythonArchive)) {
        Write-Output "Downloading build-only Python $($PythonDependency.version)..."
        Invoke-WebRequest -Uri $PythonDependency.archive_url -OutFile $PythonArchive
    } else {
        Write-Output "Using existing Python archive: $PythonArchive"
    }

    $ActualPythonHash = (Get-FileHash -LiteralPath $PythonArchive -Algorithm SHA256).Hash
    if ($ActualPythonHash -ne $PythonDependency.archive_sha256) {
        throw "Python archive checksum mismatch. Expected $($PythonDependency.archive_sha256), found $ActualPythonHash."
    }

    Write-Output 'Extracting build-only Python...'
    New-Item -ItemType Directory -Force -Path $PythonPath | Out-Null
    Expand-Archive -LiteralPath $PythonArchive -DestinationPath $PythonPath -Force
} else {
    Write-Output "Build-only Python already present: $PythonPath"
}

if (-not (Test-Path -LiteralPath $ArduinoCliExe)) {
    if (-not (Test-Path -LiteralPath $ArduinoCliArchive)) {
        Write-Output "Downloading build-only Arduino CLI $($ArduinoCliDependency.version)..."
        Invoke-WebRequest -Uri $ArduinoCliDependency.archive_url -OutFile $ArduinoCliArchive
    } else {
        Write-Output "Using existing Arduino CLI archive: $ArduinoCliArchive"
    }
    $ActualArduinoCliHash = (Get-FileHash -LiteralPath $ArduinoCliArchive -Algorithm SHA256).Hash
    if ($ActualArduinoCliHash -ne $ArduinoCliDependency.archive_sha256) {
        throw "Arduino CLI archive checksum mismatch. Expected $($ArduinoCliDependency.archive_sha256), found $ActualArduinoCliHash."
    }
    Write-Output 'Extracting build-only Arduino CLI...'
    New-Item -ItemType Directory -Force -Path $ArduinoCliPath | Out-Null
    Expand-Archive -LiteralPath $ArduinoCliArchive -DestinationPath $ArduinoCliPath -Force
} else {
    Write-Output "Build-only Arduino CLI already present: $ArduinoCliPath"
}

if (-not (Test-Path -LiteralPath $ArduinoCliExe)) {
    throw 'Arduino CLI extraction completed without the expected executable.'
}

New-Item -ItemType Directory -Force -Path $ArduinoDataPath, $ArduinoUserPath, $ArduinoDownloadsPath | Out-Null
& $ArduinoCliExe config init --overwrite --dest-file $ArduinoConfigPath
if ($LASTEXITCODE -ne 0) { throw 'Arduino CLI configuration initialization failed.' }
& $ArduinoCliExe config set directories.data $ArduinoDataPath --config-file $ArduinoConfigPath
if ($LASTEXITCODE -ne 0) { throw 'Arduino CLI data-directory configuration failed.' }
& $ArduinoCliExe config set directories.user $ArduinoUserPath --config-file $ArduinoConfigPath
if ($LASTEXITCODE -ne 0) { throw 'Arduino CLI user-directory configuration failed.' }
& $ArduinoCliExe config set directories.downloads $ArduinoDownloadsPath --config-file $ArduinoConfigPath
if ($LASTEXITCODE -ne 0) { throw 'Arduino CLI downloads-directory configuration failed.' }

if (-not (Test-Path -LiteralPath (Join-Path $Stm32CorePath 'platform.txt'))) {
    Write-Output "Installing STM32duino board package $($Stm32CoreDependency.version)..."
    & $ArduinoCliExe core update-index --config-file $ArduinoConfigPath --additional-urls $Stm32CoreDependency.board_manager_url
    if ($LASTEXITCODE -ne 0) { throw 'STM32duino board index update failed.' }
    & $ArduinoCliExe core install "$($Stm32CoreDependency.package)@$($Stm32CoreDependency.version)" --config-file $ArduinoConfigPath --additional-urls $Stm32CoreDependency.board_manager_url
    if ($LASTEXITCODE -ne 0) { throw 'STM32duino board package installation failed.' }
} else {
    Write-Output "STM32duino board package already present: $Stm32CorePath"
}

if (-not (Test-Path -LiteralPath (Join-Path $PythonPath 'python.exe'))) {
    throw 'Python extraction completed without the expected executable.'
}

if (-not (Test-Path -LiteralPath (Join-Path $PicotoolPath 'picotool\picotool.exe'))) {
    throw 'picotool extraction completed without the expected executable.'
}

if (-not (Test-Path -LiteralPath (Join-Path $ArmToolchainPath 'bin\arm-none-eabi-gcc.exe'))) {
    throw 'Arm GNU Toolchain extraction completed without the expected compiler.'
}

if (-not (Test-Path -LiteralPath (Join-Path $Stm32CorePath 'platform.txt'))) {
    throw 'STM32duino installation completed without the expected platform file.'
}

if (-not (Test-Path -LiteralPath (Join-Path $ClockworkPath 'Code\picocalc_keyboard\picocalc_keyboard.ino'))) {
    throw 'ClockworkPi source extraction completed without the expected controller sketch.'
}

Write-Output ''
Write-Output 'Bootstrap complete.'
Write-Output "Pico SDK:      $PicoSdkPath"
Write-Output "BTstack:       $BtstackPath"
Write-Output "Arm toolchain: $ArmToolchainPath"
Write-Output "picotool:      $PicotoolPath"
Write-Output "Build Python:  $PythonPath"
Write-Output "Arduino CLI:   $ArduinoCliPath"
Write-Output "STM32 core:    $Stm32CorePath"
Write-Output "STM32 XPowers: $Stm32XpowersPath"
Write-Output "Clockwork src: $ClockworkPath"
Write-Output "FreeRTOS:      $FreeRtosPath"
Write-Output "libsmb2:       $LibSmb2Path"
Write-Output "libssh2:       $LibSsh2Path"
Write-Output 'Run .\scripts\firmware.ps1 for the standard Pico 2 W. Pico Plus 2 W development is deferred.'
