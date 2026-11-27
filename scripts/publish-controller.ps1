[CmdletBinding()]
param([Parameter(Mandatory)][string]$Directory,[Parameter(Mandatory)][string]$Checkout)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$repo=(Resolve-Path $Checkout).Path
$release=(Resolve-Path $Directory).Path
$id=Split-Path $release -Leaf
if($id -cnotmatch '^535401[0-9A-F]{2}$'){throw 'Invalid build directory'}
& "$PSScriptRoot/sign-controller.ps1" -Directory $release
function Run-Git { & git -C $repo @args; if($LASTEXITCODE){throw "Git command failed: $($args[0])"} }
if((Run-Git remote get-url origin) -ne 'https://github.com/TheProfessorNQ/PicoOS-Releases.git' -or
   (Run-Git branch --show-current) -ne 'main' -or (Run-Git status --porcelain)){throw 'Use a clean public releases main checkout'}
Run-Git pull --ff-only origin main
$channel=Join-Path $repo 'controllers/preview.info'
if(Test-Path $channel){
    $old=[IO.File]::ReadAllBytes($channel)
    if($old.Length -ne 112 -or [Text.Encoding]::ASCII.GetString($old,0,8) -cne 'PCCTRL01' -or
        [BitConverter]::ToUInt32($old,8) -gt [Convert]::ToUInt32($id,16)){throw 'Cannot regress the controller preview channel'}
}
$dest=Join-Path $repo "controllers/$id"
New-Item -ItemType Directory -Force $dest | Out-Null
$files=@('initial-install.bin','controller-update.pcu','controller-source.zip','release.info')
foreach($name in $files){
    $source=Join-Path $release $name
    $target=Join-Path $dest $name
    if(Test-Path $target){
        if((Get-FileHash $target).Hash -ne (Get-FileHash $source).Hash){throw "Existing $id/$name differs"}
    }else{Copy-Item -LiteralPath $source -Destination $target}
}
$hashes=$files | ForEach-Object { ((Get-FileHash (Join-Path $dest $_)).Hash.ToLowerInvariant())+'  '+$_ }
[IO.File]::WriteAllLines((Join-Path $dest 'SHA256SUMS'),[string[]]$hashes)
Copy-Item -LiteralPath (Join-Path $release 'release.info') -Destination $channel -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/CONTROLLER-PUBLIC-INSTALL.md') -Destination (Join-Path $dest 'INSTALL.md') -Force
$guide=@"
# PicoCalc keyboard controller

**Preview build $id** for the ClockworkPi CPI2.0 board with CKS32F103RBT6 (128 KiB). This candidate awaits on-device acceptance.

* [Classic first installation or ROM recovery image]($id/initial-install.bin) and [bench instructions]($id/INSTALL.md). Keep a verified factory backup from your own unit.
* [PicoOS application update]($id/controller-update.pcu) for controllers with the PU/1 resident already installed. System Updater 0.2.0 and PicoOS Preview 5 support downloading and installing from this feed.
* [Corresponding controller source, upstream sources, licenses and build instructions]($id/controller-source.zip).
* [SHA-256 checksums]($id/SHA256SUMS).
"@
[IO.File]::WriteAllText((Join-Path $repo 'controllers/README.md'),$guide)
$readme=Join-Path $repo 'README.md'
$content=[IO.File]::ReadAllText($readme)
if(!$content.Contains('(controllers/README.md)')){
    [IO.File]::AppendAllText($readme,[Environment]::NewLine+"## Keyboard controller"+[Environment]::NewLine+[Environment]::NewLine+"[Download controller firmware, source and installation instructions](controllers/README.md)."+[Environment]::NewLine)
}
Run-Git add -- "controllers/$id" controllers/preview.info controllers/README.md README.md
& git -C $repo diff --cached --quiet
if($LASTEXITCODE -eq 1){Run-Git commit -m "Publish controller $id preview, ROM image and corresponding sources"; Run-Git push origin HEAD:main}
elseif($LASTEXITCODE){throw 'Unable to inspect staged release'}
