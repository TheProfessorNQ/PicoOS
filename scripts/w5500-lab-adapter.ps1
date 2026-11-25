[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('configure', 'restore', 'status')]
    [string]$Action = 'configure'
)

$ErrorActionPreference = 'Stop'
$Adapter = 'Ethernet 2'
$Address = '192.168.50.1'
$FirewallRule = 'PicoOS W5500 Lab TCP 19000'
$ListenerFirewallRule = 'PicoOS W5500 Native Listener'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ListenerPath = Join-Path $ProjectRoot `
    'build\host-debug\tools\w5500-lab-listener\picoos-w5500-listener.exe'
$StatusDirectory = Join-Path $ProjectRoot 'outputs\w5500-lab'
$StatusPath = Join-Path $StatusDirectory 'windows-network-status.txt'

$principal = [Security.Principal.WindowsPrincipal]::new(
    [Security.Principal.WindowsIdentity]::GetCurrent()
)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'This helper must be run as Administrator.'
}
if (-not (Get-NetAdapter -Name $Adapter -ErrorAction SilentlyContinue)) {
    throw "Network adapter '$Adapter' was not found."
}

if ($Action -eq 'status') {
    New-Item -ItemType Directory -Path $StatusDirectory -Force | Out-Null
    Get-NetIPConfiguration -InterfaceAlias $Adapter |
        Format-List * | Out-File -LiteralPath $StatusPath -Encoding utf8
    Get-NetConnectionProfile -InterfaceAlias $Adapter |
        Format-List * | Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    Get-NetFirewallProfile |
        Format-List Name, Enabled, DefaultInboundAction, DefaultOutboundAction, `
            AllowInboundRules, AllowLocalFirewallRules, PolicyStoreSourceType |
        Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    $rule = Get-NetFirewallRule -DisplayName $FirewallRule -ErrorAction SilentlyContinue
    $rule | Format-List * |
        Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    $rule | Get-NetFirewallPortFilter | Format-List * |
        Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    $rule | Get-NetFirewallAddressFilter | Format-List * |
        Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    $rule | Get-NetFirewallInterfaceFilter | Format-List * |
        Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    Get-NetFirewallApplicationFilter -Program $ListenerPath `
        -ErrorAction SilentlyContinue | Get-NetFirewallRule |
        Format-List * | Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    Get-NetFirewallRule -PolicyStore ActiveStore -DisplayName $FirewallRule `
        -ErrorAction SilentlyContinue | Format-List * |
        Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    Get-NetFirewallRule -PolicyStore ActiveStore -Enabled True `
        -Direction Inbound -Action Block -ErrorAction SilentlyContinue |
        Select-Object DisplayName, Profile, PolicyStoreSourceType, PolicyStoreSource |
        Format-Table -AutoSize |
        Out-File -LiteralPath $StatusPath -Encoding utf8 -Append
    Write-Output "Network status: $StatusPath"
    return
}

if ($Action -eq 'configure') {
    Set-NetIPInterface -InterfaceAlias $Adapter -AddressFamily IPv4 -Dhcp Disabled
    Get-NetIPAddress -InterfaceAlias $Adapter -AddressFamily IPv4 `
        -ErrorAction SilentlyContinue |
        Where-Object { $_.IPAddress -ne $Address } |
        Remove-NetIPAddress -Confirm:$false
    if (-not (Get-NetIPAddress -InterfaceAlias $Adapter -AddressFamily IPv4 `
            -IPAddress $Address -ErrorAction SilentlyContinue)) {
        New-NetIPAddress -InterfaceAlias $Adapter -IPAddress $Address `
            -PrefixLength 24 -AddressFamily IPv4 | Out-Null
    }
    Get-NetFirewallRule -DisplayName $FirewallRule -ErrorAction SilentlyContinue |
        Remove-NetFirewallRule
    New-NetFirewallRule -DisplayName $FirewallRule -Direction Inbound `
        -Action Allow -Protocol TCP -LocalPort 19000 -LocalAddress $Address `
        -Profile Any | Out-Null
    Get-NetFirewallApplicationFilter -Program $ListenerPath `
        -ErrorAction SilentlyContinue | Get-NetFirewallRule |
        Remove-NetFirewallRule
    New-NetFirewallRule -DisplayName $ListenerFirewallRule -Direction Inbound `
        -Action Allow -Program $ListenerPath -Protocol TCP -LocalPort 19000 `
        -LocalAddress $Address -Profile Any | Out-Null
}
else {
    Get-NetFirewallRule -DisplayName $FirewallRule -ErrorAction SilentlyContinue |
        Remove-NetFirewallRule
    Get-NetFirewallRule -DisplayName $ListenerFirewallRule `
        -ErrorAction SilentlyContinue | Remove-NetFirewallRule
    Get-NetIPAddress -InterfaceAlias $Adapter -AddressFamily IPv4 `
        -IPAddress $Address -ErrorAction SilentlyContinue |
        Remove-NetIPAddress -Confirm:$false
    Set-NetIPInterface -InterfaceAlias $Adapter -AddressFamily IPv4 -Dhcp Enabled
}

Get-NetIPConfiguration -InterfaceAlias $Adapter |
    Format-List InterfaceAlias, InterfaceIndex, IPv4Address, IPv4DefaultGateway
