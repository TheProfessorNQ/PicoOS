[CmdletBinding()]
param([Parameter(Mandatory)][string]$BuildDirectory)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$nm=Join-Path $root '.deps/arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi/bin/arm-none-eabi-nm.exe'
$symbols=& $nm -S --defined-only (Join-Path $BuildDirectory 'picoos.elf')
if($LASTEXITCODE){throw 'Cannot read firmware USB symbols.'}
$binary=[IO.File]::ReadAllBytes((Resolve-Path (Join-Path $BuildDirectory 'picoos.bin')))
$start=@($symbols | Where-Object { $_ -match '\s__flash_binary_start$' })
if($start.Count -ne 1){throw 'Cannot locate resident image start.'}
$flashBase=[Convert]::ToInt64(($start[0].Trim() -split '\s+')[0],16)
function Read-Descriptor([string]$name) {
    $line=@($symbols | Where-Object {$_ -match "^[0-9a-fA-F]+ [0-9a-fA-F]+ [a-zA-Z] $name$"})
    if($line.Count -ne 1){throw "Missing unique descriptor: $name"}
    $parts=$line[0] -split ' '
    $offset=[Convert]::ToInt64($parts[0],16)-$flashBase
    $length=[Convert]::ToInt32($parts[1],16)
    if($offset -lt 0 -or $length -lt 2 -or $offset+$length -gt $binary.Length){throw "Invalid descriptor bounds: $name"}
    return ,$binary[$offset..($offset+$length-1)]
}
$cfg=Read-Descriptor 'usbd_desc_cfg'
if($cfg[0] -ne 9 -or $cfg[1] -ne 2 -or ($cfg[2]+256*$cfg[3]) -ne $cfg.Length){throw 'Invalid configuration length/header.'}
$interfaces=0
$endpoints=@{}
for($offset=9;$offset -lt $cfg.Length;) {
    $length=[int]$cfg[$offset]
    if($length -lt 2 -or $offset+$length -gt $cfg.Length){throw 'Malformed USB descriptor chain.'}
    switch($cfg[$offset+1]) {
        4 {
            if($length -ne 9 -or $cfg[$offset+2] -ne $interfaces -or $cfg[$offset+3] -ne 0){
                throw "USB interfaces must be sequential: expected $interfaces, got $($cfg[$offset+2])."
            }
            ++$interfaces
        }
        5 {
            if($length -ne 7 -or !$interfaces){throw 'Malformed endpoint descriptor.'}
            $address=[int]$cfg[$offset+2]
            if(($address -band 15) -eq 0 -or $endpoints.ContainsKey($address)){throw 'Invalid/duplicate endpoint address.'}
            $endpoints[$address]=$true
        }
        11 {
            if($length -ne 8 -or $cfg[$offset+2] -ne $interfaces){throw 'IAD must precede its first interface.'}
        }
    }
    $offset+=$length
}
if($interfaces -ne $cfg[4]){throw 'Configuration interface count mismatch.'}
$device=Read-Descriptor 'usbd_desc_device'
if($device.Length -ne 18 -or $device[0] -ne 18 -or $device[1] -ne 1){throw 'Invalid device descriptor.'}
Write-Output "USB descriptors: $interfaces ordered interfaces, $($endpoints.Count) unique endpoints, $($cfg.Length)-byte configuration."
