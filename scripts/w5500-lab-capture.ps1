[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('start', 'stop')]
    [string]$Action
)

$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$outputDirectory = Join-Path $projectRoot 'outputs\w5500-lab'
$etl = Join-Path $outputDirectory 'tcp-round-trip.etl'
$text = Join-Path $outputDirectory 'tcp-round-trip.txt'
$pcap = Join-Path $outputDirectory 'tcp-round-trip.pcapng'

$principal = [Security.Principal.WindowsPrincipal]::new(
    [Security.Principal.WindowsIdentity]::GetCurrent()
)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'This helper must be run as Administrator.'
}
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null

if ($Action -eq 'start') {
    & pktmon.exe stop 2>$null | Out-Null
    & pktmon.exe filter remove | Out-Null
    & pktmon.exe filter add PicoOS-W5500-TCP -i 192.168.50.2 -t TCP -p 19000 | Out-Null
    & pktmon.exe start --capture --comp all --pkt-size 0 --file-name $etl
    if ($LASTEXITCODE -ne 0) { throw "pktmon start failed with exit code $LASTEXITCODE." }
    Write-Output "Capturing W5500 TCP packets to $etl"
}
else {
    & pktmon.exe stop
    if ($LASTEXITCODE -ne 0) { throw "pktmon stop failed with exit code $LASTEXITCODE." }
    & pktmon.exe etl2txt $etl --out $text
    if ($LASTEXITCODE -ne 0) { throw "pktmon etl2txt failed with exit code $LASTEXITCODE." }
    & pktmon.exe etl2pcap $etl --out $pcap
    if ($LASTEXITCODE -ne 0) { throw "pktmon etl2pcap failed with exit code $LASTEXITCODE." }
    & pktmon.exe filter remove | Out-Null
    Write-Output "Packet capture text: $text"
    Write-Output "Packet capture pcapng: $pcap"
}
