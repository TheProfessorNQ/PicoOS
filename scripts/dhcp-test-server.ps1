#requires -Version 7.4
[CmdletBinding()]
param([int]$InterfaceIndex=12,[string]$Directory='build/dhcp-server-20261120',[switch]$SelfTest,[switch]$Build)
$ErrorActionPreference='Stop'
$directoryPath=[IO.Path]::GetFullPath($Directory)
$null=[IO.Directory]::CreateDirectory($directoryPath)
$program=Join-Path $directoryPath 'picoos-dhcp-test.exe'
$compiler=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if(!(Test-Path -LiteralPath $compiler)){throw 'Windows .NET Framework compiler is required for this optional host helper'}
& $compiler /nologo /target:exe /optimize+ ('/out:'+$program) (Join-Path $PSScriptRoot 'dhcp-test-server.cs')
if($LASTEXITCODE){throw 'DHCP helper build failed'}
if($Build){return $program}
if($SelfTest){& $program --self-test}
else{& $program $InterfaceIndex (Join-Path $directoryPath 'server.log') (Join-Path $directoryPath 'stop') 45}
if($LASTEXITCODE){throw "DHCP helper exited with $LASTEXITCODE"}
