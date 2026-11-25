[CmdletBinding()]
param(
    [ValidatePattern('^COM[0-9]+$')]
    [string]$Port = 'COM10',

    [ValidateRange(30, 300)]
    [int]$TimeoutSeconds = 120,

    [string]$WifiFile = 'C:\Users\Professor\Desktop\wifi.txt',
    [string]$PuttyShortcut = 'C:\Users\Professor\Desktop\WindowPI.lnk',

    [ValidatePattern('^(?:[0-9]{1,3}\.){3}[0-9]{1,3}$')]
    [string]$ExpectedHost = '192.168.2.58'
)

$ErrorActionPreference = 'Stop'

function ConvertTo-HexText {
    param([Parameter(Mandatory)][string]$Text)
    $bytes = [Text.Encoding]::UTF8.GetBytes($Text)
    try {
        return [Convert]::ToHexString($bytes)
    }
    finally {
        [Array]::Clear($bytes, 0, $bytes.Length)
    }
}

function Read-KeyValueFile {
    param([Parameter(Mandatory)][string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Credential file not found: $Path"
    }
    $values = @{}
    foreach ($line in Get-Content -LiteralPath $Path) {
        if ([string]::IsNullOrWhiteSpace($line) -or $line.TrimStart().StartsWith('#')) {
            continue
        }
        if ($line -notmatch '^\s*([^:=]+?)\s*[:=]\s*(.*)\s*$') {
            throw "Credential file contains an unsupported line. Use Name=Value entries."
        }
        $values[$Matches[1].Trim().ToLowerInvariant()] = $Matches[2]
    }
    return $values
}

if (-not (Test-Path -LiteralPath $PuttyShortcut -PathType Leaf)) {
    throw "PuTTY shortcut not found: $PuttyShortcut"
}

$wifi = Read-KeyValueFile $WifiFile
$ssid = [string]$wifi['ssid']
$wifiPassword = [string]$wifi['password']
if ([string]::IsNullOrEmpty($ssid) -or $null -eq $wifi['password']) {
    throw 'wifi.txt must contain SSID and Password entries.'
}

$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($PuttyShortcut)
$shortcutArguments = [string]$shortcut.Arguments
$identityMatch = [regex]::Match(
    $shortcutArguments,
    '(?i)(?<user>[^@\s"]+)@(?<host>(?:[0-9]{1,3}\.){3}[0-9]{1,3})'
)
$passwordMatch = [regex]::Match(
    $shortcutArguments,
    '(?i)(?:^|\s)-pw\s+(?:"(?<quoted>[^"]*)"|(?<plain>\S+))'
)
if (-not $identityMatch.Success -or -not $passwordMatch.Success) {
    throw 'WindowPI.lnk does not contain the expected PuTTY user@host and -pw arguments.'
}
$sshUsername = $identityMatch.Groups['user'].Value
$targetHost = $identityMatch.Groups['host'].Value
$sshPassword = if ($passwordMatch.Groups['quoted'].Success) {
    $passwordMatch.Groups['quoted'].Value
}
else {
    $passwordMatch.Groups['plain'].Value
}
if ($targetHost -ne $ExpectedHost) {
    throw "Shortcut host $targetHost does not match the expected lab host $ExpectedHost."
}

$ssidBytes = [Text.Encoding]::UTF8.GetByteCount($ssid)
$wifiPasswordBytes = [Text.Encoding]::UTF8.GetByteCount($wifiPassword)
$sshUsernameBytes = [Text.Encoding]::UTF8.GetByteCount($sshUsername)
$sshPasswordBytes = [Text.Encoding]::UTF8.GetByteCount($sshPassword)
if ($ssidBytes -gt 32 -or $wifiPasswordBytes -gt 63 -or
    $sshUsernameBytes -gt 63 -or $sshPasswordBytes -gt 127) {
    throw 'One or more credential fields exceed the PicoOS lab protocol limit.'
}

$configurationCommand = 'CONFIG {0} {1} {2} sshauth {3} {4}' -f
    (ConvertTo-HexText $ssid),
    $(if ($wifiPasswordBytes -eq 0) { '-' } else { ConvertTo-HexText $wifiPassword }),
    $targetHost,
    (ConvertTo-HexText $sshUsername),
    (ConvertTo-HexText $sshPassword)

$serial = [System.IO.Ports.SerialPort]::new(
    $Port,
    115200,
    [System.IO.Ports.Parity]::None,
    8,
    [System.IO.Ports.StopBits]::One
)
$serial.DtrEnable = $true
$serial.RtsEnable = $true
$serial.NewLine = "`n"
$serial.ReadTimeout = 250
$serial.WriteTimeout = 3000
$sawHello = $false
$configured = $false
$sshPassed = $false
$runResult = $null
$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)

try {
    $serial.Open()
    Start-Sleep -Milliseconds 700
    $serial.DiscardInBuffer()
    $serial.Write("HELLO`r`n")
    $serial.Write($configurationCommand + "`r`n")
    $configurationCommand = $null
    $serial.Write("RUN`r`n")

    while ([DateTime]::UtcNow -lt $deadline -and $null -eq $runResult) {
        try {
            $line = $serial.ReadLine().Trim()
        }
        catch [System.TimeoutException] {
            continue
        }
        if ([string]::IsNullOrWhiteSpace($line)) {
            continue
        }
        Write-Output $line
        if ($line -like 'PICOOS-LAB|1|HELLO|PASS*') {
            $sawHello = $true
        }
        elseif ($line -like 'PICOOS-LAB|1|CONFIG|PASS*') {
            $configured = $true
        }
        elseif ($line -like 'PICOOS-LAB|1|SSH_AUTH|PASS*') {
            $sshPassed = $true
        }
        elseif ($line -like 'PICOOS-LAB|1|RUN|PASS*') {
            $runResult = $true
        }
        elseif ($line -like 'PICOOS-LAB|1|RUN|FAIL*' -or
                $line -like 'PICOOS-LAB|1|RUN|CANCELLED*') {
            $runResult = $false
        }
    }
}
finally {
    $configurationCommand = $null
    $shortcutArguments = $null
    $wifiPassword = $null
    $sshPassword = $null
    if ($serial.IsOpen) {
        $serial.Close()
    }
    $serial.Dispose()
    if ($null -ne $shell) {
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($shell)
    }
}

if (-not $sawHello) {
    throw "The device on $Port did not answer the PicoOS lab HELLO command."
}
if (-not $configured) {
    throw 'The PicoOS lab rejected the sanitized SSH/Wi-Fi configuration.'
}
if ($null -eq $runResult) {
    throw "The SSH lab did not finish within $TimeoutSeconds seconds."
}
if (-not $runResult -or -not $sshPassed) {
    throw 'The authenticated SSH lab failed; inspect the non-secret stage output above.'
}

Write-Output "PicoOS authenticated SSH physical proof: PASS ($Port -> ${targetHost}:22)"
