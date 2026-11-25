[CmdletBinding()]
param(
    [ValidatePattern('^COM[0-9]+$')]
    [string]$Port = 'COM5',

    [ValidateRange(5, 60)]
    [int]$TimeoutSeconds = 20,

    [switch]$ExternalListener
)

$ErrorActionPreference = 'Stop'
$listenAddress = [Net.IPAddress]::Any
$listenPort = 19000
$expectedPing = 'PICOOS-W5500-PING' + "`n"
$pong = 'PICOOS-W5500-PONG' + "`n"
$listener = if ($ExternalListener) {
    $null
}
else {
    [Net.Sockets.TcpListener]::new($listenAddress, $listenPort)
}
$serial = [System.IO.Ports.SerialPort]::new(
    $Port,
    115200,
    [System.IO.Ports.Parity]::None,
    8,
    [System.IO.Ports.StopBits]::One
)
$serial.DtrEnable = $true
$serial.RtsEnable = $true
$serial.NewLine = "`n"
$serial.ReadTimeout = 100
$serial.WriteTimeout = 2000
$client = $null
$stream = $null
$received = [Collections.Generic.List[byte]]::new()
$replied = $false
$firmwarePassed = $false
$firmwareFailed = $false
$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)

try {
    if ($null -ne $listener) {
        $listener.Start()
        Write-Output "PC listener ready at $($listener.LocalEndpoint) (firewall scoped to 192.168.50.1)"
    }
    else {
        Write-Output 'Using external PC listener at 192.168.50.1:19000'
    }
    $serial.Open()
    Start-Sleep -Milliseconds 600
    $serial.DiscardInBuffer()
    $serial.Write("TCP`r`n")

    while ([DateTime]::UtcNow -lt $deadline -and
           -not $firmwarePassed -and -not $firmwareFailed) {
        if ($null -ne $listener -and $null -eq $client -and $listener.Pending()) {
            $client = $listener.AcceptTcpClient()
            $stream = $client.GetStream()
            Write-Output "Accepted W5500 connection from $($client.Client.RemoteEndPoint)"
        }
        if ($null -ne $stream -and $stream.DataAvailable -and -not $replied) {
            $buffer = [byte[]]::new(128)
            $count = $stream.Read($buffer, 0, $buffer.Length)
            for ($index = 0; $index -lt $count; ++$index) {
                $received.Add($buffer[$index])
            }
            if ($received.Count -ge ([Text.Encoding]::ASCII.GetByteCount($expectedPing))) {
                $request = [Text.Encoding]::ASCII.GetString($received.ToArray())
                if ($request -ne $expectedPing) {
                    throw "Unexpected W5500 payload: '$($request.Trim())'"
                }
                Write-Output "PC received: $($request.Trim())"
                $replyBytes = [Text.Encoding]::ASCII.GetBytes($pong)
                $stream.Write($replyBytes, 0, $replyBytes.Length)
                $stream.Flush()
                $replied = $true
                Write-Output "PC replied: $($pong.Trim())"
            }
        }

        try {
            $line = $serial.ReadLine().Trim()
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                Write-Output $line
                if ($line -like 'PICOOS-W5500-LAB|1|TCP|PASS*') {
                    $firmwarePassed = $true
                }
                elseif ($line -like 'PICOOS-W5500-LAB|1|TCP|FAIL*') {
                    $firmwareFailed = $true
                }
            }
        }
        catch [System.TimeoutException] {
        }
        Start-Sleep -Milliseconds 10
    }
}
finally {
    if ($null -ne $stream) { $stream.Dispose() }
    if ($null -ne $client) { $client.Dispose() }
    if ($null -ne $listener) { $listener.Stop() }
    if ($serial.IsOpen) { $serial.Close() }
    $serial.Dispose()
}

if ($firmwareFailed) {
    throw 'The Pico reported a TCP test failure; inspect the stage output above.'
}
if (-not $firmwarePassed) {
    throw "The TCP round trip did not complete within $TimeoutSeconds seconds."
}
if (-not $ExternalListener -and -not $replied) {
    throw 'The Pico reported success without the PC receiving and replying to the test payload.'
}

Write-Output 'PicoOS W5500 physical TCP round trip: PASS'
