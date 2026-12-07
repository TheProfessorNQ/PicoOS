# PicoCalc with STM32F103R8T6 · 64 KiB

**First-install candidate for the older board. Physical acceptance is pending.** Use [initial-install-STM32F103R8T6.bin](initial-install-STM32F103R8T6.bin) from this folder. The generic initial-install.bin from the starter release targets a 128 KiB CKS controller. Both files are 65,536 bytes and both chips can identify as 0x0410. File length and ROM ID alone cannot identify the right build.

The standard Pico 2 W can run PicoOS with the original keyboard firmware while you check the board. Leave the controller stock if any of the following checks are uncertain.

## Before writing

1. Confirm the actual chip reads **STM32F103R8T6**. Record the PCB revision and take photos. Check its schematic against the [controller pin inventory](../../../docs/STM32_GPIO_INVENTORY.md), including the AXP2101 PMU on PB10/PB11, interrupt PC9, Pico enable PA13, Pico I²C PB8/PB9, backlights PA8/PC8, 8 MHz crystal, keyboard matrix and ROM serial path PA9/PA10. Confirm the DIP switch functions on this revision. The shop board's electrical checks do not establish these facts on an older board.
2. Confirm normal stock startup, arrows and F5. Set aside any pending /shared/controller-update.pcu on the SD card before first boot. Keep the display connected. Power off, unplug both USB cables, remove batteries and photograph the original switches. On a board with the matching switch arrangement set DIP 1 ON and DIP 2 OFF. Connect **only mainboard USB-C** with a data cable and press Power. Identify the CH340 port in Windows.
3. In PowerShell 7 from the private repository root, run the read-only checks below. Stop if the programmer reports protection, a different device ID, an error or a different capacity. Never unprotect, mass erase or change option bytes.

~~~powershell
$ErrorActionPreference = 'Stop'
$image = (Resolve-Path 'controller/variants/STM32F103R8T6/initial-install-STM32F103R8T6.bin').Path
$hash = '28778B9842167884DD01E7C338413E54756B5B2028B1BD436624017F0BDC3EF0'
if ((Get-FileHash $image).Hash -ne $hash) { throw 'Wrong R8 image' }
$pin = (Get-Content dependencies.lock.json -Raw | ConvertFrom-Json).local_dependencies.stm32flash
$flash = Join-Path $pin.install_directory $pin.executable
$work = (New-Item -ItemType Directory -Path ("build/r8-" + (Get-Date -Format yyyyMMdd-HHmmss)) -Force).FullName
if (!(Test-Path $flash)) {
    Invoke-WebRequest $pin.archive_url -OutFile "$work/programmer.zip"
    if ((Get-FileHash "$work/programmer.zip").Hash -ne $pin.archive_sha256) { throw 'Bad archive' }
    Expand-Archive -LiteralPath "$work/programmer.zip" -DestinationPath $pin.install_directory
}
if ((Get-FileHash $flash).Hash -ne $pin.executable_sha256) { throw 'Bad programmer' }
$rom = Read-Host 'Mainboard CH340 port, e.g. COM12'
function Run-Rom {
    & $flash @args
    if ($LASTEXITCODE) { throw "Programmer failed ($LASTEXITCODE)" }
}
function Check-R8 {
    $size = Join-Path $work ([guid]::NewGuid().ToString() + '.bin')
    Run-Rom -b 57600 $rom
    if ((Read-Host 'Enter the reported device ID including 0x') -ne '0x0410') { throw 'Wrong ID' }
    Run-Rom -c -b 57600 -S 0x1FFFF7E0:2 -r $size $rom
    if ([BitConverter]::ToString([IO.File]::ReadAllBytes($size)) -ne '40-00') { throw 'Expected 64 KiB' }
}
Check-R8
Run-Rom -c -b 57600 -S 0x08000000:65536 -r "$work/a.bin" $rom
Run-Rom -c -b 57600 -S 0x08000000:65536 -r "$work/b.bin" $rom
~~~

4. Only after both independent reads succeeded, record the real markings and verify the archive. Copy the complete evidence folder to a second storage device and confirm that the saved copies match. Do not put factory dumps in Git.

~~~powershell
@{
    controller_model = 'STM32F103R8T6'
    controller_marking = Read-Host 'Full chip marking'
    board_revision = Read-Host 'PCB revision'
    device_id = '0x0410'
    flash_bytes = 65536
    tool_version = $pin.version
    port = $rom
    independent_reads_confirmed = $true
} | ConvertTo-Json | Set-Content "$work/device.json"
$reads = @{ReadA="$work/a.bin"; ReadB="$work/b.bin"; DeviceRecord="$work/device.json"}
.\scripts\stm32-backup-verify.ps1 @reads -ArchiveDirectory "$work/original"
~~~

## Factory recovery check and installation

**The following steps write flash.** With stable power, the exact unit's verified archive and the owner's agreement, prove factory recovery first. Stop on any mismatch. Keep the case open throughout the grouped check.

~~~powershell
$factory = "$work/original/factory-read-a.bin"
if ((Get-FileHash $factory).Hash -ne (Get-FileHash "$work/b.bin").Hash) { throw 'Factory mismatch' }
Run-Rom -c -b 57600 -w $factory -v -n 0 -s 0 -e 64 $rom
Run-Rom -c -b 57600 -S 0x08000000:65536 -r "$work/restored.bin" $rom
.\scripts\stm32-backup-verify.ps1 @reads -Readback "$work/restored.bin" -ArchiveDirectory "$work/verified-restore"
~~~

Disconnect mainboard USB-C, set both switches OFF, reconnect mainboard USB-C and press Power. Confirm factory startup, arrows and F5. Power off, disconnect, re-enter the ROM programmer as above and press Power. Keep the same PowerShell session and verify the COM port again.

~~~powershell
Check-R8
if ((Get-FileHash $image).Hash -ne $hash) { throw 'Wrong R8 image' }
Run-Rom -c -b 57600 -w $image -v -n 0 -s 0 -e 64 $rom
Run-Rom -c -b 57600 -S 0x08000000:65536 -r "$work/installed.bin" $rom
if ((Get-FileHash "$work/installed.bin").Hash -ne $hash) { throw 'Readback differs' }
~~~

Disconnect mainboard USB-C and return both switches OFF. Reconnect mainboard USB-C and press Power. In one pass check launcher, arrows, F5, both brightness controls, key repeat/release, sleep/wake and Diagnostics **STOCK+ CONTROLLER 53540114**. Stop on failure and preserve the logs. Before reassembly disconnect power. For recovery use the same ROM entry and capacity check, then the factory step above with this unit's preserved original and fresh output filenames. Confirm normal factory boot. Never substitute a different Calc's backup.

## Build and subsequent updates

The variant changes only the PU/1 resident loader. It uses 7,208 of 8,192 bytes. The stock-derived application uses 50,172 of 56,320 bytes, with a separate 1,024-byte commit page. The R8 loader checks 64 KiB and the device ID. [ST ES096 §2.2.2](https://www.st.com/resource/en/errata_sheet/es096-stm32f101x8b-stm32f102x8b-and-stm32f103x8b-mediumdensity-device-limitations-stmicroelectronics.pdf#page=7) documents that the debug ID can be zero outside debug. Only this variant accepts a completely zero register with a matching Cortex-M3 core and capacity. Check chip markings and ROM identity before installation.

For later compatible application updates use F5 → System Update → Controller, or a verified PU/1 application at /shared/controller-update.pcu. Keep power and the card connected until verification completes. After interruption restore power with that same SD card. This workflow preserves the R8 loader. The first-install BIN never goes on the SD card. The existing 53540114 PCU matches this application exactly, so there is no need to install it again. Physical OS-driven recovery on the R8 remains unverified.

To reproduce from this checkout, follow [Developer Setup](../../../DEVELOPMENT.md) for the pinned host and STM32 tools. Run from the repository root with the Release host packers built and new output filenames. The regular updater build without -Controller still selects CKS32F103RBT6.

~~~powershell
.\scripts\stm32-updater-build.ps1 -Controller STM32F103R8T6
.\scripts\stm32-firmware.ps1 stock-updatable-proof
$dir = 'build/stm32-resident-updater-r8'
$elf = 'build/stm32-stock-updatable-proof-output/picocalc_keyboard.ino.elf'
$loader = "$dir/resident-NOT-ACCEPTED.bin"
& .\build\host-release\controller\controller-install-pack.exe $loader $elf "$dir/combined.bin" 53540114
if ($LASTEXITCODE) { throw 'Install pack failed' }
& .\build\host-release\controller\controller-update-pack.exe $elf "$dir/application.pcu" 53540114
if ($LASTEXITCODE) { throw 'Application pack failed' }
& .\.deps\python-build\python.exe scripts/verify-controller-r8.py "$dir/combined.bin" $loader "$dir/application.pcu"
if ($LASTEXITCODE -or (Get-FileHash "$dir/combined.bin").Hash -ne '28778B9842167884DD01E7C338413E54756B5B2028B1BD436624017F0BDC3EF0') { throw 'Release differs' }
~~~
