[CmdletBinding()]
param(
    [ValidatePattern('^COM[0-9]+$')]
    [string]$Port = 'COM3',

    [ValidateRange(3, 60)]
    [int]$TimeoutSeconds = 15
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

$sawHello = $false
$runResult = $null
$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)

try {
    $serial.Open()
    Start-Sleep -Milliseconds 600
    $serial.DiscardInBuffer()
    $serial.Write("HELLO`r`n")
    $serial.Write("RUN`r`n")

    while ([DateTime]::UtcNow -lt $deadline -and $null -eq $runResult) {
        try {
            $line = $serial.ReadLine().Trim()
        }
        catch [System.TimeoutException] {
            continue
        }
        if ([string]::IsNullOrWhiteSpace($line)) {
            continue
        }
        Write-Output $line
        if ($line -like 'PICOOS-W5500-LAB|1|HELLO|PASS*') {
            $sawHello = $true
        }
        elseif ($line -like 'PICOOS-W5500-LAB|1|RUN|PASS*') {
            $runResult = $true
        }
        elseif ($line -like 'PICOOS-W5500-LAB|1|RUN|FAIL*') {
            $runResult = $false
        }
    }
}
finally {
    if ($serial.IsOpen) {
        $serial.Close()
    }
    $serial.Dispose()
}

if (-not $sawHello) {
    throw "The device on $Port did not answer the PicoOS W5500 lab HELLO command."
}
if ($null -eq $runResult) {
    throw "The W5500 lab did not finish within $TimeoutSeconds seconds."
}
if (-not $runResult) {
    throw 'The W5500 lab reported a hardware-test failure; inspect the stage output above.'
}

Write-Output 'PicoOS W5500 physical SPI test: PASS'
