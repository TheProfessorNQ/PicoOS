[CmdletBinding()]
param([Parameter(Mandatory)][string]$PackageDirectory,
      [Parameter(Mandatory)][string]$UpdaterApp,
      [switch]$Promote,
      [string]$ReleaseNotes='Standard Pico 2 W. First installation uses the bootstrap UF2 and System Updater app. Hardware acceptance is required before stable promotion.')
$ErrorActionPreference='Stop'
$python=Join-Path (Split-Path $PSScriptRoot -Parent) '.deps/python-build/python.exe'
& $python (Join-Path $PSScriptRoot 'ota-package.py') verify $PackageDirectory $UpdaterApp
if($LASTEXITCODE){throw 'Public release artifacts do not match'}
& $python (Join-Path $PSScriptRoot 'store-catalog.py') check-bundle (Join-Path $PackageDirectory 'sd-apps.zip')
if($LASTEXITCODE){throw 'The proposed OS bundle conflicts with the App Store or its catalog is unavailable'}
$slug='TheProfessorNQ/PicoOS-Releases'
$url="https://api.github.com/repos/$slug"
$credential=("protocol=https`nhost=github.com`npath=TheProfessorNQ/PicoOS.git`n`n" | git credential fill) -join "`n" | ConvertFrom-StringData
if(!$credential.password){throw 'Sign in to GitHub using Git Credential Manager.'}
$headers=@{Authorization=('Bearer '+$credential.password);'User-Agent'='PicoOS-release-publisher';Accept='application/vnd.github+json'}
$repo=Invoke-RestMethod $url -Headers $headers
if($repo.private -or $repo.full_name -ne $slug -or $repo.default_branch -ne 'main'){throw 'Unexpected release repository'}
$package=(Resolve-Path (Join-Path $PackageDirectory 'stable.pup')).Path
$initial=(Resolve-Path (Join-Path $PackageDirectory 'first-install-pico2w.uf2')).Path
$app=(Resolve-Path $UpdaterApp).Path
$data=[IO.File]::ReadAllBytes($package)
if($data.Length -lt 152 -or [Text.Encoding]::ASCII.GetString($data,0,8) -cne 'PC2WOTA2'){throw 'Invalid update'}
$sequence=[BitConverter]::ToUInt32($data,8)
if(!$sequence -or ([long][BitConverter]::ToUInt32($data,12) + [BitConverter]::ToUInt32($data,52) -ne $data.Length-152) -or ([BitConverter]::ToUInt32($data,16) -ne 65536)){throw 'Invalid release layout'}
$body=$data[0..87] -as [byte[]]
$sig=$data[88..151] -as [byte[]]
$public=[Convert]::FromHexString('D871249D72A05A1D9B2EDABD641353CD893FDA870E7BE1A12F6FB832C4BD8CF235A1D5440F1BC4A57E8500DC364AE79FC2CAE6213CF70D05BA6772A68E5ADE0D')
$params=[Security.Cryptography.ECParameters]::new()
$params.Curve=[Security.Cryptography.ECCurve+NamedCurves]::nistP256
$q=[Security.Cryptography.ECPoint]::new();$q.X=$public[0..31];$q.Y=$public[32..63];$params.Q=$q
$verifier=[Security.Cryptography.ECDsa]::Create($params)
if(!$verifier.VerifyData($body,$sig,[Security.Cryptography.HashAlgorithmName]::SHA256)){throw 'Invalid release signature'}
$verifier.Dispose()
$digest=[Security.Cryptography.SHA256]::Create().ComputeHash($data,152,[BitConverter]::ToUInt32($data,12))
if([Convert]::ToHexString($digest) -ne [Convert]::ToHexString([byte[]]$data[20..51])){throw 'Payload digest mismatch'}
$archiveAt=152+[BitConverter]::ToUInt32($data,12)
$appDigest=[Security.Cryptography.SHA256]::Create().ComputeHash($data,$archiveAt,$data.Length-$archiveAt)
if([Convert]::ToHexString($appDigest) -ne [Convert]::ToHexString([byte[]]$data[56..87])){throw 'App archive digest mismatch'}
function Put-File($Path,[byte[]]$Bytes,[bool]$AllowChange){
    $current=Invoke-RestMethod "$url/contents/$Path" -Headers $headers -SkipHttpErrorCheck -StatusCodeVariable status
    $op=@{message="Publish PicoOS release $sequence";content=[Convert]::ToBase64String($Bytes)}
    if($status -eq 200){
        $blobHeader=[Text.Encoding]::ASCII.GetBytes("blob $($Bytes.Length)" + [char]0)
        $hasher=[Security.Cryptography.IncrementalHash]::CreateHash([Security.Cryptography.HashAlgorithmName]::SHA1)
        $hasher.AppendData($blobHeader); $hasher.AppendData($Bytes)
        $sha=[Convert]::ToHexString($hasher.GetHashAndReset()); $hasher.Dispose()
        if($current.sha -eq $sha){return}
        if(!$AllowChange){throw "Existing $Path differs"}
        $old=[Convert]::FromBase64String($current.content)
        if ($old.Length -ne 152 -or [BitConverter]::ToUInt32($old,8) -ge $sequence){throw 'Release sequence must increase'}
        $op.sha=$current.sha
    }elseif($status -ne 404){throw "GitHub HTTP $status reading $Path"}
    Invoke-RestMethod "$url/contents/$Path" -Headers $headers -Method Put -ContentType application/json -Body ($op|ConvertTo-Json) | Out-Null
}
$tag="os-$sequence"
$release=Invoke-RestMethod "$url/releases/tags/$tag" -Headers $headers -SkipHttpErrorCheck -StatusCodeVariable status
if($status -eq 404){
    $release=Invoke-RestMethod "$url/releases" -Headers $headers -Method Post -ContentType application/json -Body (@{tag_name=$tag;name="PicoOS build $sequence";prerelease=$true;body=$ReleaseNotes}|ConvertTo-Json)
}elseif($status -ne 200){throw "Cannot read release (HTTP $status)"}
foreach($asset in @(@($initial,'first-install-pico2w.uf2'),@($app,'system-updater.capp'),@($package,'picoos.pup'),@((Join-Path $PackageDirectory 'sd-apps.zip'),'sd-apps.zip'),@((Join-Path $PackageDirectory 'THIRD-PARTY-NOTICES.txt'),'THIRD-PARTY-NOTICES.txt'))){
    $path,$name=$asset
    $existing=@($release.assets|Where-Object name -eq $name)
    if($existing.Count){
        $expected='sha256:'+((Get-FileHash $path -Algorithm SHA256).Hash.ToLowerInvariant())
        if($existing[0].digest -ne $expected){throw "Existing $name differs"};continue
    }
    Invoke-RestMethod ("https://uploads.github.com/repos/$slug/releases/"+$release.id+"/assets?name=$name") -Headers $headers -Method Post -InFile $path -ContentType 'application/octet-stream' | Out-Null
}
Put-File "images/$sequence.pup" $data $false
if(!$Promote){Put-File 'preview.info' ([byte[]]$data[0..151]) $true}
if($Promote){
    Put-File 'stable.info' ([byte[]]$data[0..151]) $true
    Invoke-RestMethod "$url/releases/$($release.id)" -Headers $headers -Method Patch -ContentType application/json -Body '{"prerelease":false}' | Out-Null
}
Write-Output $release.html_url
