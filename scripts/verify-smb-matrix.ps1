#requires -Version 7.4
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$LogPath,
    [Parameter(Mandatory)][string]$ShareRoot,
    [Parameter(Mandatory)][string]$ManifestPath
)
$ErrorActionPreference = 'Stop'
$log = Get-Content -LiteralPath $LogPath -Raw -Encoding utf8
if ($log -notmatch '(?m)^smb_test finished result=0\r?$' -or
    $log -notmatch '(?m)^smb_test wifi_loss_recovery=PASS source=preserved final=complete staging=absent\r?$' -or
    $log -notmatch '(?m)^smb_test download_loss_recovery=PASS import=' -or
    $log -notmatch '(?m)^smb_test rejected_login result=-10\r?$' -or
    $log -notmatch '(?m)^smb_test authentication_recovery=PASS saved_profile=unchanged\r?$') {
    throw 'Hardware matrix did not pass; preserve its evidence and diagnose the failure.'
}
$cases = [regex]::Matches($log, '(?m)^smb_test PASS bytes=(\d+) export=Automation/([^\r\n]+?) import=[^\r\n]+ sha256=([0-9a-f]{64})\r?$')
if ($cases.Count -ne 9) { throw 'Expected exactly nine size/name round trips.' }
$sizes = @(0,1,4095,4096,4097,65537,2097153,257,258)
$root = Join-Path ([IO.Path]::GetFullPath($ShareRoot)) 'Automation'
$run = $null
$rows = @()
foreach ($case in $cases) {
    $length = [int]$case.Groups[1].Value
    $name = $case.Groups[2].Value
    if ($name -notmatch '^(smb-auto-[0-9a-f]{16})' -or $name.IndexOfAny([char[]]'/\') -ge 0) {
        throw 'Unexpected diagnostic filename.'
    }
    if ($null -eq $run) { $run = $Matches[1] }
    if ($Matches[1] -ne $run -or $length -notin $sizes) { throw 'Mixed run or unexpected length.' }
    $sizes = @($sizes | Where-Object { $_ -ne $length })
    $bytes = [byte[]]::new($length)
    for ($i = 0; $i -lt $length; $i++) {
        $bytes[$i] = ($i * 37 + [int][Math]::Floor($i / 256) + 11) % 256
    }
    $expected = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes))
    $file = Get-Item -LiteralPath (Join-Path $root $name)
    $actual = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
    if ($file.PSIsContainer -or $file.Name -cne $name -or $file.Length -ne $length -or $actual -ne $expected -or
        $case.Groups[3].Value -ne $expected) { throw "Size/hash mismatch: $name" }
    $nameBytes = [Text.Encoding]::UTF8.GetByteCount($name)
    if ($length -eq 257 -and $name -cne "$run-tolerance ± ⌖.bin") { throw 'Unicode filename mismatch.' }
    if ($length -eq 258 -and $nameBytes -ne 160) { throw 'Maximum filename length mismatch.' }
    $rows += [pscustomobject]@{ Name=$name; Bytes=$length; NameBytes=$nameBytes; SHA256=$actual }
}
if ($sizes.Count) { throw 'Missing size cases.' }
$recovered = Get-Item -LiteralPath (Join-Path $root "$run-link-loss.bin")
$recoveredHash = (Get-FileHash -LiteralPath $recovered.FullName).Hash
$large = $rows | Where-Object Bytes -eq 2097153
if ($recovered.PSIsContainer -or $recovered.Length -ne 2097153 -or $recoveredHash -ne $large.SHA256) {
    throw 'Recovered export differs from the independently generated source pattern.'
}
$rows += [pscustomobject]@{ Name=$recovered.Name; Bytes=$recovered.Length;
    NameBytes=[Text.Encoding]::UTF8.GetByteCount($recovered.Name); SHA256=$recoveredHash }
foreach ($suffix in @('cancel-0.bin','cancel-1.bin')) {
    if (Test-Path -LiteralPath (Join-Path $root "$run-$suffix")) { throw 'Cancelled final was published.' }
}
$leftovers = @(Get-ChildItem -LiteralPath $root -Force | Where-Object { $_.Name.StartsWith(".picoos-$run") })
if ($leftovers.Count) { throw 'This completed run left temporary files.' }
$sentinel = Join-Path $root '.picoos-staging-directory.bin.part/KEEP.txt'
if ((Get-FileHash -LiteralPath $sentinel).Hash -ne 'B1D35A7113CEF2285D9485B4FFDF3392DBB82A9697AD2542A56AE4170FD2496A' -or
    (Test-Path -LiteralPath (Join-Path $root 'staging-directory.bin'))) {
    throw 'The staging-directory fixture was changed or published.'
}
$rows | ConvertTo-Json | Set-Content -LiteralPath $ManifestPath -Encoding utf8
Write-Output "PASS: $run; nine round trips plus recovered export independently verified; cancellation/staging checks passed."
