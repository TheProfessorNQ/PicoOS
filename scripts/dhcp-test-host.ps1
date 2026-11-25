#requires -Version 7.4
#requires -RunAsAdministrator
[CmdletBinding()]
param([string]$Directory='build/dhcp-server-20261120')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
Set-Location -LiteralPath $root
$dir=[IO.Path]::GetFullPath($Directory)
$null=New-Item -ItemType Directory -Force -Path $dir
$created=@()
try {
    $adapter=Get-NetAdapter -Name 'Ethernet 2'
    if($adapter.MacAddress -ne 'F8-E4-3B-6C-F7-E3'){throw 'Ethernet 2 is not the approved USB adapter'}
    $addresses=@(Get-NetIPAddress -InterfaceIndex $adapter.ifIndex -AddressFamily IPv4)
    if(!($addresses | Where-Object {$_.IPAddress -eq '192.168.50.1' -and $_.PrefixLength -eq 24})){
        throw 'Expected isolated 192.168.50.1/24 configuration is absent; no addresses changed'
    }
    if(@(Get-NetUDPEndpoint -LocalPort 67 -ErrorAction SilentlyContinue).Count){throw 'UDP 67 is already occupied'}
    $addresses | Select-Object InterfaceAlias,IPAddress,PrefixLength | ConvertTo-Json | Set-Content (Join-Path $dir 'original-addresses.json')
    $program=& (Join-Path $PSScriptRoot 'dhcp-test-server.ps1') -Directory $dir -Build
    & $program --self-test
    if($LASTEXITCODE){throw 'DHCP helper self-test failed'}
    $prefix='PicoOS temporary DHCP 20261120'
    foreach($suffix in @('in','out','isolation')){
        if(Get-NetFirewallRule -Name "$prefix $suffix" -ErrorAction SilentlyContinue){throw 'A prior DHCP test rule exists; inspect before restarting'}
    }
    New-NetFirewallRule -Name "$prefix in" -DisplayName "$prefix in" -Direction Inbound -Action Allow `
        -Program $program -Protocol UDP -LocalPort 67 -RemotePort 68 -InterfaceAlias 'Ethernet 2' -Profile Any | Out-Null
    $created+="$prefix in"
    New-NetFirewallRule -Name "$prefix out" -DisplayName "$prefix out" -Direction Outbound -Action Allow `
        -Program $program -Protocol UDP -LocalPort 67 -RemotePort 68 -InterfaceAlias 'Ethernet 2' -Profile Any | Out-Null
    $created+="$prefix out"
    $other=@(Get-NetAdapter | Where-Object {$_.ifIndex -ne $adapter.ifIndex -and $_.Status -ne 'Not Present'} | Select-Object -ExpandProperty Name)
    if($other.Count){
        New-NetFirewallRule -Name "$prefix isolation" -DisplayName "$prefix isolation" -Direction Outbound -Action Block `
            -Program $program -Protocol UDP -LocalPort 67 -InterfaceAlias $other -Profile Any | Out-Null
        $created+="$prefix isolation"
    }
    [pscustomobject]@{Pid=$PID;Started=[DateTime]::UtcNow;Interface=$adapter.ifIndex;Program=$program;Rules=$created} |
        ConvertTo-Json | Set-Content (Join-Path $dir 'running.json')
    $child=Start-Process -FilePath $program -WindowStyle Hidden -PassThru -ArgumentList @(
        $adapter.ifIndex,('"'+(Join-Path $dir 'server.log')+'"'),('"'+(Join-Path $dir 'stop')+'"'),45)
    $child.Id | Set-Content (Join-Path $dir 'server-pid.txt')
    $child.WaitForExit()
    if($child.ExitCode){throw "DHCP helper exited with $($child.ExitCode)"}
}catch{
    $_ | Out-String | Set-Content (Join-Path $dir 'failure.txt')
    throw
}finally{
    foreach($name in $created){Remove-NetFirewallRule -Name $name -ErrorAction Continue}
    [DateTime]::UtcNow.ToString('O') | Set-Content (Join-Path $dir 'stopped.txt')
}
