#requires -Version 7.4
[CmdletBinding()]
param(
    [ValidateSet('Build','Info','Probe100K','Probe1M')][string]$Action='Build',
    [ValidatePattern('^COM[0-9]+$')][string]$Port='COM11',
    [string]$LogPath='build/w5500-picocalc-probe.log'
)
$ErrorActionPreference='Stop'
$ProjectRoot=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if($Action -eq 'Build') {
    . (Join-Path $PSScriptRoot 'visual-studio.ps1')
    $vs=Find-CalcVisualStudioRoot
    $cmake=Find-CalcCMake $vs
    $ninja=Find-CalcNinja $vs
    Import-CalcVisualStudioEnvironment $vs
    $sdk=Join-Path $ProjectRoot '.deps/pico-sdk'
    $arm=Join-Path $ProjectRoot '.deps/arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi'
    $pythonBuild=Join-Path $ProjectRoot '.deps/python-build/python.exe'
    $picotoolRoot=Join-Path $ProjectRoot '.deps/pico-tools'
    $build=Join-Path $ProjectRoot 'build/w5500-picocalc-probe'
    $env:PICO_SDK_PATH=$sdk
    $env:PICO_TOOLCHAIN_PATH=$arm
    $env:PICOTOOL_FETCH_FROM_GIT_PATH=$picotoolRoot
    $env:PATH="$arm/bin;$env:PATH"
    & $cmake -S (Join-Path $ProjectRoot 'proofs/w5500-picocalc') -B $build -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$ninja" -DCMAKE_BUILD_TYPE=Release -DPICO_BOARD=pico2_w `
        -DPICO_PLATFORM=rp2350-arm-s "-DPICO_SDK_PATH=$sdk" "-DPICO_TOOLCHAIN_PATH=$arm" `
        "-DPython3_EXECUTABLE=$pythonBuild"
    if($LASTEXITCODE){throw 'Probe configure failed'}
    & $cmake --build $build --parallel 2
    if($LASTEXITCODE){throw 'Probe build failed'}
    Get-FileHash (Join-Path $build 'picoos-w5500-picocalc.uf2')
    return
}
$serial=[IO.Ports.SerialPort]::new($Port,115200)
$serial.DtrEnable=$true
$serial.ReadTimeout=500
$serial.WriteTimeout=3000
$serial.NewLine="`n"
$logFull=[IO.Path]::GetFullPath($LogPath)
$null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($logFull))
$log=[IO.StreamWriter]::new($logFull,$true,[Text.UTF8Encoding]::new($false))
$log.AutoFlush=$true
try {
    $serial.Open()
    $serial.DiscardInBuffer()
    $serial.WriteLine('')
    $serial.WriteLine($Action.ToUpperInvariant())
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    while([DateTime]::UtcNow -lt $deadline) {
        try {$line=$serial.ReadLine().TrimEnd("`r")} catch [TimeoutException] {continue}
        $log.WriteLine($line)
        Write-Output $line
        if($Action -eq 'Info' -and $line.StartsWith('W5500P READY ')){return}
        if($line.StartsWith('W5500P DONE ')) {
            if($line -ne 'W5500P DONE result=0 close=0 revoke=0'){throw 'Probe failed; preserve log, do not automatically retry'}
            return
        }
    }
    throw 'Probe timed out; do not automatically retry'
} finally {$serial.Dispose();$log.Dispose()}
