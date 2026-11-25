#requires -Version 7.4
[CmdletBinding()]
param([switch]$Test)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$compiler = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
if (!(Test-Path -LiteralPath $compiler)) { throw '.NET Framework 4.8 C# compiler is required.' }
$out = Join-Path $root 'outputs/PicoOS Screenshots'
$build = Join-Path $root 'build/screenshot-viewer'
$null = New-Item -ItemType Directory -Force -Path $out,$build
$source = Join-Path $root 'tools/screenshot-viewer/PicoScreen.cs'
$exe = Join-Path $out 'PicoOS Screenshots.exe'
& $compiler /nologo /target:winexe /optimize+ /warnaserror+ /r:System.Windows.Forms.dll /r:System.Drawing.dll "/out:$exe" $source
if ($LASTEXITCODE -ne 0) { throw 'Screenshot viewer build failed.' }
Copy-Item -LiteralPath (Join-Path $root 'tools/screenshot-viewer/README.txt') -Destination $out -Force
[ordered]@{ artifact='PicoOS Screenshots.exe'; bytes=(Get-Item -LiteralPath $exe).Length;
    sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;
    source='tools/screenshot-viewer/PicoScreen.cs'; protocol='PUI1 capture-only';
    live_device_verified=$false } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $out 'manifest.json') -Encoding utf8
if ($Test) {
    $testExe = Join-Path $build 'screenshot-tests.exe'
    & $compiler /nologo /target:exe /optimize+ /warnaserror+ /r:System.Windows.Forms.dll /r:System.Drawing.dll "/out:$testExe" $source
    if ($LASTEXITCODE -ne 0) { throw 'Screenshot test build failed.' }
    & $testExe --self-test
    if ($LASTEXITCODE -ne 0) { throw 'Screenshot tests failed.' }
}
Write-Output "Built: $exe (not launched; no device accessed)"
