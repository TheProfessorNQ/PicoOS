[CmdletBinding()]
param([Parameter(Mandatory)][string[]]$Package,[Parameter(Mandatory)][string]$Certificate,
      [Parameter(Mandatory)][string]$Checkout,[switch]$Diagnostic,[switch]$Seed,[switch]$Push)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$python=Join-Path $root '.deps/python-build/python.exe'
$checkoutPath=(Resolve-Path $Checkout).Path
if(!(Test-Path (Join-Path $checkoutPath '.git'))){throw 'Use a checkout of the public binary feed.'}
$remote=(& git -C $checkoutPath remote get-url origin).Trim()
if($Push -and $remote -notin @('https://github.com/TheProfessorNQ/PicoOS-Releases.git','https://github.com/TheProfessorNQ/PicoOS-Releases','git@github.com:TheProfessorNQ/PicoOS-Releases.git')){throw 'Unexpected destination for direct publishing. Use a branch and pull request.'}
if($Push -and ((& git -C $checkoutPath status --porcelain) -or ((& git -C $checkoutPath branch --show-current) -ne 'main'))){throw 'Publish from a clean main in the binary checkout.'}
if($Push){& git -C $checkoutPath pull --ff-only origin main;if($LASTEXITCODE){throw 'Cannot fast-forward the binary checkout'}}
$work=Join-Path $root ('build/store-signing/'+[guid]::NewGuid().ToString('N'))
$certPath=(Resolve-Path $Certificate).Path
$cert=[IO.File]::ReadAllBytes($certPath)
if($cert.Length -ne 128){throw 'Invalid publisher certificate'}
$anchor=[Convert]::FromHexString('D871249D72A05A1D9B2EDABD641353CD893FDA870E7BE1A12F6FB832C4BD8CF235A1D5440F1BC4A57E8500DC364AE79FC2CAE6213CF70D05BA6772A68E5ADE0D')
$ep=[Security.Cryptography.ECParameters]::new();$ep.Curve=[Security.Cryptography.ECCurve+NamedCurves]::nistP256
$q=[Security.Cryptography.ECPoint]::new();$q.X=$anchor[0..31];$q.Y=$anchor[32..63];$ep.Q=$q
$rootSigner=[Security.Cryptography.ECDsa]::Create($ep)
try{
    if(!$rootSigner.VerifyData([byte[]]([Text.Encoding]::ASCII.GetBytes('PCASPUB1')+$cert[0..63]),[byte[]]$cert[64..127],[Security.Cryptography.HashAlgorithmName]::SHA256)){throw 'Certificate is not enrolled by this PicoOS release authority'}
}finally{$rootSigner.Dispose()}
$argsList=@('--checkout',$checkoutPath,'--certificate',$certPath,'--work',$work)
if($Diagnostic){$argsList+='--diagnostic'}
if($Seed){$argsList+='--seed'}
$argsList+=@($Package|ForEach-Object {(Resolve-Path -LiteralPath $_).Path})
$script=Join-Path $PSScriptRoot 'store-catalog.py'
& $python $script prepare @argsList
if($LASTEXITCODE){throw 'Invalid package or catalog'}
$key=[Security.Cryptography.CngKey]::Open('PicoOS app publisher P256 v1')
$signer=[Security.Cryptography.ECDsaCng]::new($key)
try{
    $xy=$signer.ExportParameters($false).Q
    if([Convert]::ToHexString([byte[]]($xy.X+$xy.Y)) -ne [Convert]::ToHexString([byte[]]$cert[0..63])){throw 'Certificate does not match the local app publisher'}
    foreach($request in Get-ChildItem $work -Filter *.request){
        $sig=$signer.SignData([IO.File]::ReadAllBytes($request.FullName),[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.DSASignatureFormat]::IeeeP1363FixedFieldConcatenation)
        [IO.File]::WriteAllBytes([IO.Path]::ChangeExtension($request.FullName,'sig'),$sig)
    }
}finally{$signer.Dispose();$key.Dispose()}
& $python $script assemble @argsList
if($LASTEXITCODE){throw 'Catalog assembly failed'}
if($Push){
    & git -C $checkoutPath add -- store
    if($LASTEXITCODE){throw 'Unable to stage catalog'}
    & git -C $checkoutPath diff --cached --quiet
    if($LASTEXITCODE -eq 0){Write-Output 'Catalog already current';return}
    & git -C $checkoutPath commit -m 'Publish signed PicoOS app catalog'
    if($LASTEXITCODE){throw 'Unable to record catalog'}
    & git -C $checkoutPath push origin HEAD:main
    if($LASTEXITCODE){throw 'Concurrent publish or missing write access. Reapply to a current checkout or open a pull request.'}
}
