[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ElfPath,
    [Parameter(Mandatory)][string]$Objdump
)

$ErrorActionPreference = 'Stop'
$Disassembly = (& $Objdump -d -C $ElfPath) -join "`n"
if ($LASTEXITCODE -ne 0) { throw 'Cannot disassemble firmware for flash-safety audit.' }
$Worker = [regex]::Match($Disassembly,
    '(?m)^([0-9a-f]+) <\(anonymous namespace\)::flash_safety_worker\(void\*\)>:\r?\n((?:[^\r\n]+\r?\n)+)')
if (-not $Worker.Success) { throw 'Missing persistent flash-safety worker.' }
$Address = [Convert]::ToUInt32($Worker.Groups[1].Value, 16)
if ($Address -lt 0x20000000 -or $Address -ge 0x20080000) {
    throw 'Flash-safety worker is not in SRAM.'
}
$Body = $Worker.Groups[2].Value
$Disable = [regex]::Matches($Body, '\bcpsid\s+i\b')
$Restore = [regex]::Matches($Body, '\bmsr\s+PRIMASK,')
$Calls = [regex]::Matches($Body, '\sbl(?:\.w)?\s+[^\r\n]+')
if ($Disable.Count -ne 1 -or $Restore.Count -ne 1 -or
    $Disable[0].Index -ge $Restore[0].Index -or $Calls.Count -ne 1 -or
    $Calls[0].Index -ge $Disable[0].Index -or
    $Calls[0].Value -notmatch 'ulTaskGenericNotifyTake' -or
    $Body -match '\s(?:blx|bx|tbb|tbh)\s' -or
    $Body -notmatch '\bwfe\b' -or $Body -notmatch '\bsev\b') {
    throw 'Flash-safety instructions changed: review SRAM execution and IRQ boundaries before flashing.'
}
# No branch may leave the SRAM function except the notification call above,
# which runs before IRQ disable. This catches out-of-line atomic tail calls.
$Last = [regex]::Matches($Body, '(?m)^\s*([0-9a-f]+):')
$End = [Convert]::ToUInt32($Last[$Last.Count - 1].Groups[1].Value, 16) + 4
foreach ($Branch in [regex]::Matches($Body, '\s(b(?:eq|ne|cs|cc|hs|lo|mi|pl|vs|vc|hi|ls|ge|lt|gt|le)?(?:\.[nw])?|cbz|cbnz)\s+(?:r\d+,\s*)?([0-9a-f]+)\s+<')) {
    $Destination = [Convert]::ToUInt32($Branch.Groups[2].Value, 16)
    if ($Destination -lt $Address -or $Destination -ge $End) {
        throw 'Flash-safety worker branches outside its SRAM function.'
    }
}
Write-Output 'Flash safety: SRAM worker, inline lockout, scheduler call outside IRQ-disabled interval'
