#requires -Version 7.4
#requires -RunAsAdministrator
[CmdletBinding()]
param([ValidateRange(1,300)][int]$Seconds=60,
      [string]$Directory='build/bootp-client-20261120')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
Set-Location -LiteralPath $root
$dir=[IO.Path]::GetFullPath($Directory)
$null=[IO.Directory]::CreateDirectory($dir)
$program=Join-Path $dir 'picoos-bootp-client.exe'
$created=@()
try {
    $adapter=Get-NetAdapter -Name 'Ethernet 2'
    if($adapter.MacAddress -ne 'F8-E4-3B-6C-F7-E3'){throw 'Wrong USB adapter; no network changes made'}
    $addresses=@(Get-NetIPAddress -InterfaceIndex $adapter.ifIndex -AddressFamily IPv4)
    if(!($addresses | Where-Object {$_.IPAddress -eq '192.168.50.1' -and $_.PrefixLength -eq 24})){
        throw 'Expected isolated 192.168.50.1/24 is absent; no addresses changed'
    }
    if(@(Get-NetUDPEndpoint -LocalPort 68 -ErrorAction SilentlyContinue).Count){throw 'UDP 68 already occupied; do not interrupt its owner'}
    $addresses | Select-Object InterfaceAlias,IPAddress,PrefixLength | ConvertTo-Json |
        Set-Content (Join-Path $dir 'original-addresses.json')
    $compiler=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
    & $compiler /nologo /target:exe /optimize+ ('/out:'+$program) (Join-Path $PSScriptRoot 'bootp-test-client.cs')
    if($LASTEXITCODE){throw 'BOOTP helper build failed'}
    & $program --self-test
    if($LASTEXITCODE){throw 'BOOTP packet checks failed'}
    $prefix='PicoOS temporary BOOTP client 20261120'
    foreach($suffix in @('in','out','isolation')){
        if(Get-NetFirewallRule -Name "$prefix $suffix" -ErrorAction SilentlyContinue){throw 'Prior BOOTP rule exists; inspect before restarting'}
    }
    New-NetFirewallRule -Name "$prefix in" -DisplayName "$prefix in" -Direction Inbound -Action Allow `
        -Program $program -Protocol UDP -LocalPort 68 -RemotePort 67 -InterfaceAlias 'Ethernet 2' -Profile Any | Out-Null
    $created+="$prefix in"
    New-NetFirewallRule -Name "$prefix out" -DisplayName "$prefix out" -Direction Outbound -Action Allow `
        -Program $program -Protocol UDP -LocalPort 68 -RemotePort 67 -InterfaceAlias 'Ethernet 2' -Profile Any | Out-Null
    $created+="$prefix out"
    $other=@(Get-NetAdapter | Where-Object {$_.ifIndex -ne $adapter.ifIndex -and $_.Status -ne 'Not Present'} | Select-Object -ExpandProperty Name)
    if($other.Count){
        New-NetFirewallRule -Name "$prefix isolation" -DisplayName "$prefix isolation" -Direction Outbound -Action Block `
            -Program $program -Protocol UDP -InterfaceAlias $other -Profile Any | Out-Null
        $created+="$prefix isolation"
    }
    $stamp=Get-Date -Format 'HHmmss'
    $log=Join-Path $dir "client-$stamp.log"
    $stop=Join-Path $dir "stop-$stamp"
    [pscustomobject]@{Pid=$PID;Program=$program;Rules=$created;Log=$log;Stop=$stop;Seconds=$Seconds} |
        ConvertTo-Json | Set-Content (Join-Path $dir 'running.json')
    & $program $adapter.ifIndex $log $stop $Seconds
    if($LASTEXITCODE){throw "BOOTP helper exited with $LASTEXITCODE"}
    Get-Content -LiteralPath $log -Tail 5
}finally{
    foreach($name in $created){Remove-NetFirewallRule -Name $name -ErrorAction Continue}
    [DateTime]::UtcNow.ToString('O') | Set-Content (Join-Path $dir 'stopped.txt')
}
