[CmdletBinding()]
param([Parameter(Mandatory)][uint32]$Sequence,
      [string]$BuildDirectory='build/firmware-pico2w-validation-storage-capture-controller-update-bluetooth-data-ota',
      [switch]$IncludeApps,
      [Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$python=Join-Path $root '.deps/python-build/python.exe'
$pack=Join-Path $PSScriptRoot 'ota-package.py'
$key=[Security.Cryptography.CngKey]::Open('PicoOS release signing P256 v1')
$signer=[Security.Cryptography.ECDsaCng]::new($key)
try {
    $pub=$signer.ExportParameters($false)
    $expected='D871249D72A05A1D9B2EDABD641353CD893FDA870E7BE1A12F6FB832C4BD8CF235A1D5440F1BC4A57E8500DC364AE79FC2CAE6213CF70D05BA6772A68E5ADE0D'
    if([Convert]::ToHexString([byte[]]($pub.Q.X+$pub.Q.Y)) -ne $expected){throw 'Release key mismatch'}
    $options = @()
    if ($IncludeApps) { $options += '--include-apps' }
    & $python $pack prepare $BuildDirectory $Destination $Sequence @options
    if($LASTEXITCODE){throw 'Invalid bootstrap or OS build'}
    $header=[IO.File]::ReadAllBytes((Join-Path $Destination 'header.bin'))
    $signature=$signer.SignData($header,[Security.Cryptography.HashAlgorithmName]::SHA256,
        [Security.Cryptography.DSASignatureFormat]::IeeeP1363FixedFieldConcatenation)
    [IO.File]::WriteAllBytes((Join-Path $Destination 'signature.bin'),$signature)
    & $python $pack assemble $BuildDirectory $Destination $Sequence @options
    if($LASTEXITCODE){throw 'OTA packaging failed'}
} finally { $signer.Dispose(); $key.Dispose() }
