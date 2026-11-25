#requires -Version 7.4
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot)
$folder=Join-Path $root ('build/stm32-backup-test-'+[guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $folder
$image=[byte[]]::new(65536)
[BitConverter]::GetBytes([uint32]0x20005000).CopyTo($image,0)
[BitConverter]::GetBytes([uint32]0x08000101).CopyTo($image,4)
$a=Join-Path $folder 'a.bin';$b=Join-Path $folder 'b.bin';$record=Join-Path $folder 'device.json'
[IO.File]::WriteAllBytes($a,$image);[IO.File]::WriteAllBytes($b,$image)
$device=@{device_id='0x0410';controller_model='STM32F103R8T6';flash_bytes=65536;board_revision='synthetic';controller_marking='synthetic';tool_version='test';port='NONE';independent_reads_confirmed=$true}
$device |
    ConvertTo-Json | Set-Content -LiteralPath $record
$verify=Join-Path $root 'scripts/stm32-backup-verify.ps1'
$archive=Join-Path $folder 'archive'
& $verify -ReadA $a -ReadB $b -ArchiveDirectory $archive -DeviceRecord $record
function Reject([scriptblock]$Action) {
    $failed=$false;try { & $Action } catch { $failed=$true }
    if (!$failed) { throw 'Expected rejection did not occur.' }
}
Reject { & $verify -ReadA $a -ReadB $a -ArchiveDirectory (Join-Path $folder 'same') -DeviceRecord $record }
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory $archive -DeviceRecord $record }
$image[100]=42;[IO.File]::WriteAllBytes($b,$image)
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'different') -DeviceRecord $record }
[IO.File]::WriteAllBytes($b,[byte[]]::new(12))
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'short') -DeviceRecord $record }
[IO.File]::WriteAllBytes($b,[byte[]]::new(65536))
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'vectors') -DeviceRecord $record }
# Exact-unit 128 KiB CKS backup must retain even an erased upper half. A
# plausible reset entry in that half is valid only for the larger reviewed part.
$large=[byte[]]::new(131072)
[BitConverter]::GetBytes([uint32]0x20005000).CopyTo($large,0)
[BitConverter]::GetBytes([uint32]0x08010101).CopyTo($large,4)
[IO.File]::WriteAllBytes($a,$large);[IO.File]::WriteAllBytes($b,$large)
$device.controller_model='CKS32F103RBT6';$device.flash_bytes=131072
$device | ConvertTo-Json | Set-Content -LiteralPath $record
$largeArchive=Join-Path $folder 'large'
& $verify -ReadA $a -ReadB $b -ArchiveDirectory $largeArchive -DeviceRecord $record
$manifest=Get-Content (Join-Path $largeArchive 'manifest.json') -Raw | ConvertFrom-Json
if ($manifest.image_bytes -ne 131072 -or $manifest.controller_model -ne 'CKS32F103RBT6' -or
    $manifest.restore_readback_verified -or $manifest.physical_stock_regression_verified) { throw 'Incorrect CKS evidence manifest' }
$device.controller_model='STM32F103R8T6'
$device | ConvertTo-Json | Set-Content -LiteralPath $record
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'wrong-model') -DeviceRecord $record }
$device.controller_model='UNKNOWN'
$device | ConvertTo-Json | Set-Content -LiteralPath $record
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'unknown-model') -DeviceRecord $record }
$device.controller_model='CKS32F103RBT6'
$device | ConvertTo-Json | Set-Content -LiteralPath $record
[IO.File]::WriteAllBytes($b,$image)
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'truncated-cks') -DeviceRecord $record }
$large[120000]=42;[IO.File]::WriteAllBytes($b,$large)
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'upper-mismatch') -DeviceRecord $record }
[BitConverter]::GetBytes([uint32]0x08020001).CopyTo($large,4)
[IO.File]::WriteAllBytes($a,$large);[IO.File]::WriteAllBytes($b,$large)
Reject { & $verify -ReadA $a -ReadB $b -ArchiveDirectory (Join-Path $folder 'entry-outside') -DeviceRecord $record }
Write-Output 'Factory backup verifier: 64/128 KiB archives, model/capacity checks, upper-half mismatch, truncation, vectors and immutable evidence passed. Synthetic files only.'
