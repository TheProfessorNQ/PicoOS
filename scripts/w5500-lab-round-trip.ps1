[CmdletBinding()]
param(
    [ValidatePattern('^COM[0-9]+$')]
    [string]$Port = 'COM5'
)

$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$listener = Join-Path $projectRoot `
    'build\host-debug\tools\w5500-lab-listener\picoos-w5500-listener.exe'
$testScript = Join-Path $PSScriptRoot 'w5500-lab-network-test.ps1'
$outputDirectory = Join-Path $projectRoot 'outputs\w5500-lab'
$standardOutput = Join-Path $outputDirectory 'native-listener.out.txt'
$standardError = Join-Path $outputDirectory 'native-listener.err.txt'

if (-not (Test-Path -LiteralPath $listener)) {
    throw "Native listener is missing: $listener`nRun .\scripts\dev.ps1 build first."
}
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
$process = Start-Process -FilePath $listener -WorkingDirectory $projectRoot `
    -WindowStyle Hidden -RedirectStandardOutput $standardOutput `
    -RedirectStandardError $standardError -PassThru

try {
    Start-Sleep -Milliseconds 600
    if ($process.HasExited) {
        throw "Native listener exited before the test (code $($process.ExitCode))."
    }
    & $testScript -Port $Port -TimeoutSeconds 20 -ExternalListener
    if (-not $process.WaitForExit(5000)) {
        throw 'Native listener did not finish after the Pico reported its result.'
    }
    Get-Content -LiteralPath $standardOutput
    if (Test-Path -LiteralPath $standardError) {
        Get-Content -LiteralPath $standardError
    }
    if ($process.ExitCode -ne 0) {
        throw "Native listener failed with exit code $($process.ExitCode)."
    }
}
finally {
    if (-not $process.HasExited) {
        Stop-Process -Id $process.Id -Force
    }
    $process.Dispose()
}
