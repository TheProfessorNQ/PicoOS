[CmdletBinding()]
param(
    [ValidatePattern('^COM[0-9]+$')]
    [string]$Port = 'COM10',

    [ValidateRange(5, 60)]
    [int]$TimeoutSeconds = 20
)

$ErrorActionPreference = 'Stop'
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
$serial.ReadTimeout = 250
$serial.WriteTimeout = 2000

$radioReady = $false
$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
$nextHello = [DateTime]::MinValue

try {
    $serial.Open()
    Start-Sleep -Milliseconds 500
    $serial.DiscardInBuffer()

    while ([DateTime]::UtcNow -lt $deadline -and -not $radioReady) {
        if ([DateTime]::UtcNow -ge $nextHello) {
            $serial.Write("HELLO`r`n")
            $nextHello = [DateTime]::UtcNow.AddSeconds(1)
        }
        try {
            $line = $serial.ReadLine().Trim()
        }
        catch [System.TimeoutException] {
            continue
        }
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        Write-Output $line
        if ($line -like 'BTLAB|HELLO|PASS|ready=1*') {
            $radioReady = $true
        }
        elseif ($line -like 'BTLAB|READY|FAIL*') {
            throw "The Bluetooth lab reported radio initialization failure: $line"
        }
    }
}
finally {
    if ($serial.IsOpen) { $serial.Close() }
    $serial.Dispose()
}

if (-not $radioReady) {
    throw "The device on $Port did not report a ready Classic/LE radio within $TimeoutSeconds seconds."
}

Write-Output 'PicoOS loose-Pico dual-mode Bluetooth radio bring-up: PASS'
