[CmdletBinding()]
param([string]$Destination = 'outputs/PicoOS GPIO Candidate - 2026-11-21')
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Push-Location $root
try {
    if(Test-Path -LiteralPath $Destination){throw 'Destination already exists; choose a new candidate folder.'}
    $firmware='build/firmware-pico2w-validation-storage-capture-controller-update-bluetooth-data'
    $resident='build/stm32-resident-updater/resident-NOT-ACCEPTED.bin'
    $application='build/stm32-stock-updatable-proof-output/picocalc_keyboard.ino.elf'
    $install='build/host-debug/controller/controller-install-pack.exe'
    $update='build/host-debug/controller/controller-update-pack.exe'
    foreach($file in @("$firmware/picoos.uf2", "$firmware/picoos.bin",$resident,$application,$install,$update)){
        if(!(Test-Path -LiteralPath $file)){throw "Missing build artifact: $file"}
    }
    $apps=@(Get-ChildItem apps -Directory | Where-Object {Test-Path -LiteralPath (Join-Path $_.FullName 'app.toml')})
    if($apps.Count -ne 28){throw 'App inventory changed; review this coordinated package.'}
    foreach($app in $apps){
        $package="build/apps-pico2w/packages/$($app.Name).capp"
        if(!(Test-Path -LiteralPath $package)){throw "Missing app: $package"}
        & ./build/host-debug/tools/capp-pack/capp-pack.exe validate $package
        if($LASTEXITCODE){throw "Invalid package: $package"}
    }
    New-Item -ItemType Directory -Path "$Destination/controller","$Destination/sdcard/apps/Diagnostics","$Destination/docs" -Force | Out-Null
    & ./.deps/python-build/python.exe -X utf8 ./scripts/clean-pico2w-uf2.py "$firmware/picoos.uf2" "$Destination/PicoOS - CLEAN INSTALL - Pico 2 W.uf2"
    if($LASTEXITCODE){throw 'Clean UF2 preparation failed.'}
    Copy-Item -LiteralPath "$firmware/picoos.uf2" -Destination "$Destination/PicoOS - SAME LAYOUT UPDATE ONLY.uf2"
    & $install $resident $application "$Destination/controller/initial-NOT-ACCEPTED.bin" 53540113
    if($LASTEXITCODE){throw 'Combined controller packaging failed.'}
    & $update $application "$Destination/controller/application-NOT-ACCEPTED.pcu" 53540113
    if($LASTEXITCODE){throw 'Controller update packaging failed.'}
    $personal=@('bootp-assign','calculator','character-map','dice-roller','feature-fit','gage-worksheet','grinding-tracker','network-scanner','notepad','ssh-terminal','tcp-terminal','thermal-adjust','universal-remote','usb-keyboard')
    foreach($app in $apps){
        $folder=if($personal -contains $app.Name){"$Destination/sdcard/apps"}else{"$Destination/sdcard/apps/Diagnostics"}
        Copy-Item -LiteralPath "build/apps-pico2w/packages/$($app.Name).capp" -Destination $folder
    }
    Copy-Item docs/GPIO_INSTALLATION.md "$Destination/START HERE.md"
    foreach($doc in @('APP_GPIO.md','EXTENDED_INSTALLATION.md','MONDAY_INSTALLATION.md','STM32_RECOVERY.md','CONTROLLER_UPDATE.md','SHUTDOWN_SERVICE.md','APP_DEFINED_BLUETOOTH.md','BLUETOOTH_HID_API.md','BLUETOOTH_CLIENT_SERVICES.md','HOSTNAME_LOOKUP.md','RADIO_DEMAND.md','FLASH_LAYOUT_UPGRADE.md')){
        Copy-Item -LiteralPath "docs/$doc" -Destination "$Destination/docs"
    }
    $metadata=[ordered]@{stage='Software candidate; physical acceptance pending';target='standard Pico 2 W';abi='0.28';flash_layout=4;resident_reservation=1572864;controller_build='53540113';controller_protocol='1.3';apps=$apps.Count;generated=(Get-Date).ToUniversalTime().ToString('o')}
    $metadata | ConvertTo-Json | Set-Content -Encoding utf8 "$Destination/candidate.json"
    $resolved=(Resolve-Path $Destination).Path
    $lines=@(Get-ChildItem -LiteralPath $resolved -Recurse -File | Sort-Object FullName | ForEach-Object {
        $relative=$_.FullName.Substring($resolved.Length+1).Replace('\','/')
        "$((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash)  $relative"
    })
    $lines | Set-Content -Encoding ascii "$Destination/SHA256SUMS"
    Write-Output "Prepared $resolved. No hardware was accessed."
} finally {Pop-Location}


