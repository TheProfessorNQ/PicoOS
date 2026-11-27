[CmdletBinding()]
param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
& "$root/.deps/python-build/python.exe" "$PSScriptRoot/controller-release.py" $Directory
if($LASTEXITCODE){throw 'Controller source or images failed validation'}
$key=[Security.Cryptography.CngKey]::Open('PicoOS release signing P256 v1')
$signer=[Security.Cryptography.ECDsaCng]::new($key)
try {
    $q=$signer.ExportParameters($false).Q
    $expected='D871249D72A05A1D9B2EDABD641353CD893FDA870E7BE1A12F6FB832C4BD8CF235A1D5440F1BC4A57E8500DC364AE79FC2CAE6213CF70D05BA6772A68E5ADE0D'
    if([Convert]::ToHexString([byte[]]($q.X+$q.Y)) -ne $expected){throw 'Unexpected release authority'}
    $body=[IO.File]::ReadAllBytes((Join-Path $Directory 'descriptor-body.bin'))
    $file=Join-Path $Directory 'release.info'
    $format=[Security.Cryptography.DSASignatureFormat]::IeeeP1363FixedFieldConcatenation
    $hash=[Security.Cryptography.HashAlgorithmName]::SHA256
    if(Test-Path $file){
        $existing=[IO.File]::ReadAllBytes($file)
        if($existing.Length -ne 112 -or [Convert]::ToHexString($body) -ne [Convert]::ToHexString([byte[]]$existing[0..47]) -or
            !$signer.VerifyData($body,[byte[]]$existing[48..111],$hash,$format)){throw 'Controller release ID already in use'}
    }else{
        $sig=$signer.SignData($body,$hash,$format)
        [IO.File]::WriteAllBytes($file,[byte[]]($body+$sig))
    }
} finally {$signer.Dispose();$key.Dispose()}
