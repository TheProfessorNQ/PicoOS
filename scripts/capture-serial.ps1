[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidatePattern('^COM[0-9]+$')]
    [string]$Port,

    [ValidateRange(1, 3600)]
    [int]$Seconds = 120,

    [string]$OutputPath,
    # Optional operator stop signal for grouped physical tests. Closing through
    # finally releases the serial port before the next maintenance operation.
    [string]$StopFile
)

$ErrorActionPreference = 'Stop'
if ($StopFile) {
    $StopFile = [IO.Path]::GetFullPath($StopFile, (Get-Location).Path)
    if (Test-Path -LiteralPath $StopFile) { throw 'Capture stop file already exists; choose a new path.' }
}
function Capture-Requested {
    return [DateTime]::UtcNow -lt $Deadline -and
        (-not $StopFile -or -not [IO.File]::Exists($StopFile))
}
if (-not $OutputPath) {
    $Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
    $OutputPath = Join-Path $Root ("build/serial-{0}-{1}.log" -f $Port, (Get-Date -Format 'yyyyMMdd-HHmmss'))
}
$OutputPath = [IO.Path]::GetFullPath($OutputPath, (Get-Location).Path)
$null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($OutputPath))
$Log = [IO.StreamWriter]::new($OutputPath, $false, [Text.UTF8Encoding]::new($false))
$Log.AutoFlush = $true
$Deadline = [DateTime]::UtcNow.AddSeconds($Seconds)
$Connected = $false
Write-Host "Listening for $Port. Saving to $OutputPath"
try {
    while (Capture-Requested) {
        $Serial = [IO.Ports.SerialPort]::new($Port, 115200)
        $Serial.Encoding = [Text.UTF8Encoding]::new($false)
        $Serial.DtrEnable = $true
        $Serial.ReadTimeout = 250
        try {
            try {
                $Serial.Open()
                $Connected = $true
            } catch [IO.IOException], [UnauthorizedAccessException] {
                Start-Sleep -Milliseconds 150
                continue
            }
            $Pending = [Text.StringBuilder]::new()
            while (Capture-Requested) {
                try {
                    $Character = [char]$Serial.ReadChar()
                } catch [TimeoutException] {
                    continue
                } catch [IO.IOException], [InvalidOperationException] {
                    break
                } catch {
                    # Windows can wrap a USB disconnect as a native canceled
                    # operation rather than IOException. Reopen within the same
                    # bounded capture window without losing the existing log.
                    Write-Warning "Serial read interrupted on ${Port}: $($_.Exception.Message) Reconnecting."
                    break
                }
                if ($Character -eq [char]10) {
                    $Line = $Pending.ToString()
                    $null = $Pending.Clear()
                    $Log.WriteLine($Line)
                    Write-Output $Line
                } elseif ($Character -ne [char]13 -and $Pending.Length -lt 4096) {
                    $null = $Pending.Append($Character)
                }
            }
            if ($Pending.Length -gt 0) { $Log.WriteLine($Pending.ToString()) }
        } finally {
            $Serial.Dispose()
        }
    }
} finally {
    $Log.Dispose()
}
if (-not $Connected) { throw "Could not open $Port during the capture window." }
