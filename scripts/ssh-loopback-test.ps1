#requires -Version 7.4
[CmdletBinding()]
param(
    [ValidateSet('Baseline','Stress','WriteStalls')]
    [string]$Mode='Baseline',
    [ValidateSet('Debug','Release')]
    [string]$Configuration='Release'
)
$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$runtimePython=Join-Path $env:USERPROFILE '.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe'
$fixturePython=Join-Path $projectRoot 'build/ssh-test-python'
$fixtureBinary=Join-Path $projectRoot ("build/host-{0}/tests/host/calc_ssh_terminal_loopback.exe" -f $Configuration.ToLowerInvariant())
foreach($required in @($runtimePython,$fixturePython,$fixtureBinary)) {
    if(!(Test-Path -LiteralPath $required)){throw "Missing existing test dependency: $required"}
}
$argumentsForFixture=@()
if($Mode -eq 'Stress'){$argumentsForFixture+='--stress'}
if($Mode -eq 'WriteStalls'){$argumentsForFixture+='--write-stalls'}
# Host-only disposable Paramiko server, bound by the fixture to 127.0.0.1.
# No installation, real server credentials, firmware flash or arbitrary command.
$bootstrap='import sys,runpy; sys.path.insert(0,sys.argv.pop(1)); sys.argv=sys.argv[1:]; runpy.run_path(sys.argv[0],run_name="__main__")'
$log=Join-Path $projectRoot ("build/ssh-loopback-{0}.log" -f $Mode.ToLowerInvariant())
Push-Location $projectRoot
try {
    [Diagnostics.Process]::GetCurrentProcess().PriorityClass='BelowNormal'
    & $runtimePython -c $bootstrap $fixturePython 'tests/host/ssh_terminal_loopback.py' $fixtureBinary @argumentsForFixture *> $log
    $testExit=$LASTEXITCODE
    Get-Content -LiteralPath $log -Tail 12
    if($testExit -ne 0){throw "SSH $Mode failed (exit $testExit); see $log"}
    Write-Output "SSH $Mode passed; log: $log"
} finally {Pop-Location}
