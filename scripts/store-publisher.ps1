[CmdletBinding()]
param([Parameter(Mandatory)][ValidateSet('request','authorize')][string]$Action,
      [Parameter(Mandatory)][string]$PublicKeyFile, [string]$CertificateFile)
$ErrorActionPreference='Stop'
$keyName='PicoOS app publisher P256 v1'
if($Action -eq 'request'){
    if(![Security.Cryptography.CngKey]::Exists($keyName)){
        $options=[Security.Cryptography.CngKeyCreationParameters]::new()
        $options.ExportPolicy=[Security.Cryptography.CngExportPolicies]::None
        $options.KeyUsage=[Security.Cryptography.CngKeyUsages]::Signing
        $key=[Security.Cryptography.CngKey]::Create([Security.Cryptography.CngAlgorithm]::ECDsaP256,$keyName,$options)
    }else{$key=[Security.Cryptography.CngKey]::Open($keyName)}
    $signer=[Security.Cryptography.ECDsaCng]::new($key)
    try{
        $xy=$signer.ExportParameters($false).Q
        [IO.File]::WriteAllBytes($PublicKeyFile,[byte[]]($xy.X+$xy.Y))
    }finally{$signer.Dispose();$key.Dispose()}
    return
}
if(!$CertificateFile){throw 'Provide -CertificateFile for the signed public enrollment.'}
$public=[IO.File]::ReadAllBytes($PublicKeyFile)
if($public.Length -ne 64){throw 'Expected a 64-byte uncompressed public coordinate pair'}
$key=[Security.Cryptography.CngKey]::Open('PicoOS release signing P256 v1')
$signer=[Security.Cryptography.ECDsaCng]::new($key)
try{
    $sig=$signer.SignData([byte[]]([Text.Encoding]::ASCII.GetBytes('PCASPUB1')+$public),[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.DSASignatureFormat]::IeeeP1363FixedFieldConcatenation)
    [IO.File]::WriteAllBytes($CertificateFile,[byte[]]($public+$sig))
}finally{$signer.Dispose();$key.Dispose()}
