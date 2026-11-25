#requires -Version 7.4
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Port,
    [Parameter(Mandatory)][ValidateSet('List','Stat','Get','Put','Mkdir','Remove')][string]$Action,
    [string]$RemotePath = '/apps',
    [string]$LocalPath,
    [switch]$Force,
    [string]$LogPath,
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ExpectedSHA256
)

$ErrorActionPreference = 'Stop'
if ($RemotePath -match '[^\x20-\x7e]' -or -not $RemotePath.StartsWith('/')) {
    throw 'PFT1 currently requires an absolute ASCII SD path, such as /shared/test.bin.'
}
if ($Action -in @('Get','Put') -and -not $LocalPath) { throw 'Get and Put require -LocalPath.' }
if ($Action -eq 'Remove' -and -not $ExpectedSHA256) { throw 'Remove requires -ExpectedSHA256 from a verified backup; directories cannot be removed.' }
$remoteHex = [Convert]::ToHexString([Text.Encoding]::ASCII.GetBytes($RemotePath)).ToLowerInvariant()
$token = [Guid]::NewGuid().ToString('N').Substring(0,8)
if ($token -eq '00000000') { $token = '00000001' }
$script:pftSequence = 0
$serial = [IO.Ports.SerialPort]::new($Port,115200,[IO.Ports.Parity]::None,8,[IO.Ports.StopBits]::One)
$serial.ReadTimeout = 500
$serial.WriteTimeout = 5000
$serial.NewLine = "`n"
$serial.DtrEnable = $true
$serial.RtsEnable = $true
$sessionOpen = $false
$downloadTemp = $null
function Request([string]$Body) {
    $sequence = $script:pftSequence
    $script:pftSequence++
    $serial.WriteLine("PFT1 $token $sequence $Body")
    $deadline = [DateTime]::UtcNow.AddSeconds(60)
    while ([DateTime]::UtcNow -lt $deadline) {
        try { $line = $serial.ReadLine().TrimEnd("`r") }
        catch [TimeoutException] { continue }
        if ($LogPath -and $line -and -not $line.StartsWith('@PFT1')) {
            Add-Content -LiteralPath $LogPath -Value $line
        }
        if ($line -match "^@PFT1 $token $sequence (OK|ERR) (.*)$") {
            if ($Matches[1] -eq 'ERR') { throw "PicoOS USB file request failed: $($Matches[2])" }
            return $Matches[2]
        }
    }
    throw 'USB file response timed out. No automatic write retry was attempted; reopen the session to recover.'
}
function RemoteStat {
    $reply = Request "STAT $remoteHex"
    if ($reply -notmatch '^(\d+) ([0-9a-f]{64})$') { throw 'Invalid STAT reply.' }
    $size = [long]$Matches[1]; $sha = $Matches[2]
    if ($size -gt 4MB) { throw 'File exceeds the first-version 4 MiB transfer limit.' }
    return [pscustomobject]@{ Path=$RemotePath; Size=$size; SHA256=$sha }
}
try {
    try { $serial.Open() }
    catch { throw "Could not open $Port. Close any serial capture/Lab window using it. $($_.Exception.Message)" }
    $serial.DiscardInBuffer()
    # A leading delimiter discards any incomplete host frame from a prior session.
    $serial.Write("`n")
    $chunk = Request 'OPEN'
    $sessionOpen = $true
    if ($chunk -ne '512') { throw 'Unsupported USB transfer chunk size.' }
    switch ($Action) {
        'Stat' { RemoteStat }
        'List' {
            for ($index=0; $index -le 4096; $index++) {
                $reply = Request "LIST $remoteHex $index"
                if ($reply -eq 'END') { break }
                if ($reply -notmatch '^([DF]) (\d+) ([0-9a-f]+)$') { throw 'Invalid directory reply.' }
                [pscustomobject]@{
                    Type=$Matches[1]; Size=[long]$Matches[2]
                    Name=[Text.Encoding]::UTF8.GetString([Convert]::FromHexString($Matches[3]))
                }
            }
        }
        'Mkdir' { $null = Request "MKDIR $remoteHex"; Write-Output "Directory ready: $RemotePath" }
        'Remove' { $null = Request "REMOVE $remoteHex $($ExpectedSHA256.ToLowerInvariant())"; Write-Output "Removed hash-matched file: $RemotePath" }
        'Put' {
            $sourcePath = (Resolve-Path -LiteralPath $LocalPath).Path
            $stream = [IO.File]::OpenRead($sourcePath)
            try {
                if ($stream.Length -gt 4MB) { throw 'File exceeds the first-version 4 MiB transfer limit.' }
                $sha = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($stream)).ToLowerInvariant()
                $stream.Position = 0
                $null = Request "PUT $remoteHex $($stream.Length) $sha"
                $buffer = [byte[]]::new(512)
                [long]$offset = 0
                while (($count = $stream.Read($buffer,0,$buffer.Length)) -gt 0) {
                    $dataHex = [Convert]::ToHexString($buffer,0,$count).ToLowerInvariant()
                    $reply = Request "DATA $offset $dataHex"
                    $offset += $count
                    if ($reply -ne "$offset") { throw 'Upload acknowledgement offset mismatch.' }
                    if (($offset % 32768) -eq 0 -or $offset -eq $stream.Length) {
                        Write-Progress -Id 171 -Activity 'PicoOS SD upload' -Status "$offset / $($stream.Length) bytes" -PercentComplete ([int](100*$offset/$stream.Length))
                    }
                    if (($offset % 262144) -eq 0 -or $offset -eq $stream.Length) {
                        Write-Verbose "Uploaded $offset / $($stream.Length) bytes; publication still pending."
                    }
                }
                Write-Progress -Id 171 -Activity 'PicoOS SD upload' -Status 'Verifying and committing file' -PercentComplete 100
                $null = Request 'COMMIT'
                Write-Output "Uploaded and verified $offset bytes to $RemotePath; SHA256=$sha"
            } finally { $stream.Dispose() }
        }
        'Get' {
            $remote = RemoteStat
            $destination = [IO.Path]::GetFullPath($LocalPath)
            if ((Test-Path -LiteralPath $destination) -and -not $Force) { throw 'Destination exists; use -Force to replace it.' }
            $parent = [IO.Path]::GetDirectoryName($destination)
            if (-not (Test-Path -LiteralPath $parent)) { $null = New-Item -ItemType Directory -Path $parent -Force }
            $downloadTemp = "$destination.pft-download-$token"
            $stream = [IO.File]::Open($downloadTemp,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
            try {
                [long]$offset=0
                while ($offset -lt $remote.Size) {
                    $reply = Request "READ $remoteHex $offset"
                    if ($reply -notmatch '^(?:[0-9a-f]{2}){1,512}$') { throw 'Invalid/empty file chunk.' }
                    $data = [Convert]::FromHexString($reply)
                    if ($data.Length -gt $remote.Size-$offset) { throw 'Remote file size changed during download.' }
                    $stream.Write($data,0,$data.Length); $offset += $data.Length
                    if (($offset % 32768) -eq 0 -or $offset -eq $remote.Size) {
                        Write-Progress -Id 171 -Activity 'PicoOS SD download' -Status "$offset / $($remote.Size) bytes" -PercentComplete ([int](100*$offset/$remote.Size))
                    }
                    if (($offset % 262144) -eq 0 -or $offset -eq $remote.Size) {
                        Write-Verbose "Downloaded $offset / $($remote.Size) bytes; checksum verification still pending."
                    }
                }
                $stream.Flush($true)
            } finally { $stream.Dispose() }
            if ((Get-FileHash -LiteralPath $downloadTemp -Algorithm SHA256).Hash -ne $remote.SHA256) {
                throw 'Download checksum mismatch; original destination preserved.'
            }
            [IO.File]::Move($downloadTemp,$destination,[bool]$Force)
            $downloadTemp=$null
            Write-Output "Downloaded and verified $($remote.Size) bytes to $destination; SHA256=$($remote.SHA256)"
        }
    }
} finally {
    Write-Progress -Id 171 -Activity 'PicoOS SD transfer' -Completed
    if ($sessionOpen -and $serial.IsOpen) {
        try { $null = Request 'CLOSE' } catch { Write-Warning "Session could not close: $($_.Exception.Message) PicoOS abandons idle sessions after 20 seconds." }
    }
    $serial.Dispose()
    if ($downloadTemp -and (Test-Path -LiteralPath $downloadTemp)) {
        Remove-Item -LiteralPath $downloadTemp
    }
}
