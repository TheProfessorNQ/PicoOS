#requires -Version 7.4
[CmdletBinding()]
param([switch]$InstallTools)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = Split-Path $PSScriptRoot -Parent
$deps = (Get-Content -Raw -LiteralPath "$root/dependencies.lock.json" | ConvertFrom-Json).local_dependencies
$board = $deps.keyboard_receiver_core
$cli = Join-Path $root "$($deps.arduino_cli.install_directory)/arduino-cli.exe"
$cliArgs = @('--config-file', (Join-Path $root $deps.arduino_cli.config_file), '--additional-urls', $board.board_manager_url)
$packageRoot = Join-Path $root "$($deps.arduino_cli.data_directory)/packages/adafruit/hardware/nrf52/$($board.version)"
if ($InstallTools) {
    & $cli core update-index @cliArgs
    $index = Get-Content -Raw -LiteralPath "$root/$($deps.arduino_cli.data_directory)/package_adafruit_index.json" | ConvertFrom-Json
    $release = $index.packages.platforms | Where-Object { $_.architecture -eq 'nrf52' -and $_.version -eq $board.version }
    if ($release.checksum -ne "SHA-256:$($board.archive_sha256)" -or $release.url -ne $board.archive_url) {
        throw 'Board index disagrees with dependencies.lock.json'
    }
    & $cli core install "$($board.package)@$($board.version)" @cliArgs
}
if (!(Test-Path -LiteralPath "$packageRoot/boards.txt")) {throw 'Run bootstrap.ps1, then keyboard-receiver.ps1 -InstallTools.'}
$build = Join-Path $root 'build/nrf-keyboard-receiver'
& $cli compile @cliArgs --jobs 2 --fqbn $board.fqbn --build-path $build --build-property 'compiler.c.elf.extra_flags=-Wl,--wrap=TinyUSB_Device_Init,--wrap=_ZN11BLESecurity13_eventHandlerEP9ble_evt_t' "$root/accessories/keyboard-receiver/receiver"
$uf2 = Join-Path $build 'Keyboard-Receiver.uf2'
& "$root/$($deps.python_build_tool.install_directory)/python.exe" "$packageRoot/tools/uf2conv/uf2conv.py" -f 0xADA52840 -c -o $uf2 "$build/receiver.ino.hex"
$data = [IO.File]::ReadAllBytes($uf2)
if (!$data.Length -or $data.Length % 512) {throw 'Invalid UF2 length'}
for ($offset = 0; $offset -lt $data.Length; $offset += 512) {
    $n = $offset / 512
    $address = [BitConverter]::ToUInt32($data, $offset+12)
    if ([BitConverter]::ToUInt32($data,$offset) -ne 0x0A324655u -or
        [BitConverter]::ToUInt32($data,$offset+4) -ne 0x9E5D5157u -or
        [BitConverter]::ToUInt32($data,$offset+8) -ne 0x2000 -or
        $address -ne 0x26000+256*$n -or $address+256 -gt 0xED000 -or
        [BitConverter]::ToUInt32($data,$offset+16) -ne 256 -or
        [BitConverter]::ToUInt32($data,$offset+20) -ne $n -or
        [BitConverter]::ToUInt32($data,$offset+24) -ne $data.Length/512 -or
        [BitConverter]::ToUInt32($data,$offset+28) -ne 0xADA52840u -or
        [BitConverter]::ToUInt32($data,$offset+508) -ne 0x0AB16F30u) {
        throw "Unexpected receiver UF2 block $n"
    }
}
Write-Output "Receiver application image: $uf2"
