#requires -Version 7.4
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../../scripts/remote-ui-frame.ps1')
$source = [byte[]]::new(320 * 320 * 3)
for ($i = 0; $i -lt $source.Length; ++$i) { $source[$i] = ($i * 17 + 3) -band 255 }
$valid = [Collections.Generic.List[string]]::new()
$valid.Add('BEGIN 320 320 RGB666')
for ($y = 0; $y -lt 320; ++$y) {
    for ($part = 0; $part -lt 4; ++$part) {
        $offset = $y * 960 + $part * 240
        $hex = [Convert]::ToHexString($source, $offset, 240).ToLowerInvariant()
        $valid.Add("ROW $y $part $hex")
    }
}
$digest = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($source))
$valid.Add('END ' + $digest.ToLowerInvariant())
$valid.Add('OK SNAP')
function Check-Frame([string]$Name, [string[]]$Lines, [bool]$Accept) {
    $reader = @{ Lines=$Lines; Index=0 }
    $read = {
        if ($reader.Index -ge $reader.Lines.Count) { throw 'Simulated disconnect/timeout' }
        $reader.Lines[$reader.Index++]
    }.GetNewClosure()
    $rejected = $false
    try { $decoded = Read-PicoOsScreenFrame $read } catch { $rejected = $true }
    if ($rejected -eq $Accept) { throw "Unexpected acceptance result: $Name" }
    if ($Accept -and ([Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($decoded)) -ne $digest -or
        $reader.Index -ne $Lines.Count)) { throw 'Frame bytes/completion not fully verified' }
    Write-Output "PASS $Name"
}
Check-Frame 'complete frame' $valid.ToArray() $true
foreach ($case in 'dimensions','duplicate','out-of-order','truncated-row','bad-hex','bad-checksum','missing-completion') {
    $lines = $valid.ToArray()
    switch ($case) {
        dimensions { $lines[0]='BEGIN 65535 65535 RGB666' }
        duplicate { $lines[2]=$lines[1] }
        out-of-order { $lines[1]=$lines[2] }
        truncated-row { $lines[1]=$lines[1].Substring(0,$lines[1].Length-2) }
        bad-hex { $lines[1]=$lines[1].Substring(0,$lines[1].Length-1)+'z' }
        bad-checksum { $lines[-2]='END '+('0'*64) }
        missing-completion { $lines[-1]='OK OPEN' }
    }
    Check-Frame $case $lines $false
}
Check-Frame 'disconnect mid-frame' $valid.ToArray()[0..125] $false
Check-Frame 'disconnect after digest' $valid.ToArray()[0..1281] $false
