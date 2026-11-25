#requires -Version 7.4
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Address,
    [Parameter(Mandatory)][string]$OutputPath
)
$ErrorActionPreference='Stop'
$ip=[Net.IPAddress]::Parse($Address)
if($ip.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork){throw 'An IPv4 LAN address is required'}
$output=[IO.Path]::GetFullPath($OutputPath)
if(Test-Path -LiteralPath $output){throw 'Choose a new capture path; existing evidence will not be overwritten'}
$listener=[Net.Sockets.TcpListener]::new($ip,19104)
$client=$null
$file=$null
try {
    $listener.Start()
    Write-Host "READY $Address`:19104 (one connection, no forwarding to a printer)"
    $accept=$listener.AcceptTcpClientAsync()
    if(-not $accept.Wait(60000)){throw 'No capture connection within 60 seconds'}
    $client=$accept.Result
    $stream=$client.GetStream()
    $stream.ReadTimeout=20000
    $file=[IO.File]::Open($output,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
    $buffer=[byte[]]::new(4096)
    $total=0
    $deadline=[DateTime]::UtcNow.AddSeconds(60)
    while([DateTime]::UtcNow -lt $deadline){
        $count=$stream.Read($buffer,0,$buffer.Length)
        if($count -eq 0){break}
        $total+=$count
        if($total -gt 65536){throw 'Capture exceeds the bounded diagnostic size'}
        $file.Write($buffer,0,$count)
    }
    if([DateTime]::UtcNow -ge $deadline){throw 'Capture did not close within 60 seconds'}
    $file.Dispose();$file=$null
    $hash=(Get-FileHash -LiteralPath $output).Hash
    Write-Output "CAPTURE COMPLETE bytes=$total SHA256=$hash file=$output"
} finally {
    if($null -ne $file){$file.Dispose()}
    if($null -ne $client){$client.Dispose()}
    $listener.Stop()
}
