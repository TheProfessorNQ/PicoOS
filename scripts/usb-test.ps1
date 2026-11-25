#requires -Version 7.4
[CmdletBinding()]
param(
    [string]$Port = 'COM11',
    [Parameter(Mandatory)][ValidateSet('PDF','FILES','RESOURCES','LOADER','PRINT','PRINT_CANCEL','CLOCK','WIFI_RECOVER','TRANSPORT','SHARED','SMB','TRANSPORT_FAST','PRINT_CAPTURE','PSRAM_ISOLATED','PSRAM_SHARED','PSRAM_OFF','PSRAM','CONTROLLER_RTC','CONTROLLER_POWER','CONTROLLER_SLEEP','SHUTDOWN')][string]$Test,
    [switch]$ConfirmIsolatedColdBoot,
    [switch]$ConfirmAlignedColdBoot,
    [switch]$ExpectCancellation,
    [switch]$SetCurrentTime,
    [string]$LogPath = 'build/usb-test.log'
)
$ErrorActionPreference='Stop'
if ($SetCurrentTime -and $Test -ne 'CONTROLLER_RTC') { throw 'SetCurrentTime is only supported for CONTROLLER_RTC.' }
if ($Test -eq 'PSRAM_SHARED' -and -not $ConfirmAlignedColdBoot) { throw 'Confirm reviewed aligned W5500 wiring, no conflicting accessories, and cold power-on, then use -ConfirmAlignedColdBoot. This is a physical assertion, not device detection.' }
if ($ExpectCancellation -and $Test -ne 'PSRAM') { throw 'ExpectCancellation is supported only for the PSRAM fixture.' }
if ($Test -eq 'PSRAM_ISOLATED' -and -not $ConfirmIsolatedColdBoot) { throw 'Confirm J703 has no accessory attached and the Calc has been cold power-cycled, then use -ConfirmIsolatedColdBoot. This is a physical assertion, not device detection.' }
$token=[Guid]::NewGuid().ToString('N').Substring(0,8)
if($token -eq '00000000'){$token='00000001'}
$serial=[IO.Ports.SerialPort]::new($Port,115200)
$serial.Encoding=[Text.UTF8Encoding]::new($false)
$serial.DtrEnable=$true
$serial.ReadTimeout=500
$serial.WriteTimeout=5000
$serial.NewLine="`n"
$logFull=[IO.Path]::GetFullPath($LogPath)
$null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($logFull))
$log=[IO.StreamWriter]::new($logFull,$true,[Text.UTF8Encoding]::new($false))
$log.AutoFlush=$true
$opened=$false
$queued=$false
$script:psramCancelled=$false
$script:psramCancelledReturn=$false
function Wait-Line([string]$pattern){
    $deadline=[DateTime]::UtcNow.AddSeconds($(if ($Test -in @('SMB','PSRAM')) { 600 } else { 120 }))
    while([DateTime]::UtcNow -lt $deadline){
        try{$line=$serial.ReadLine().TrimEnd("`r")}catch [TimeoutException]{continue}
        if($line){$log.WriteLine($line);Write-Host $line}
        if($line -eq '[app info] buffered_memory cancelled'){$script:psramCancelled=$true}
        if($line -eq 'stage2 returned status=0 app=-16'){$script:psramCancelledReturn=$true}
        if($line -match "^@PFT1 $token \d+ ERR (.*)$"){throw "Test request rejected: $($Matches[1])"}
        if($line -match $pattern){return $Matches[1]}
    }
    throw 'Test timed out; do not automatically retry. Check device logs/recovery first.'
}
try{
    $serial.Open();$serial.DiscardInBuffer();$serial.Write("`n")
    $serial.WriteLine("PFT1 $token 0 OPEN")
    $null=Wait-Line "^@PFT1 $token 0 OK (.*)$"
    $opened=$true
    $argument = if ($SetCurrentTime) { ' ' + [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() } else { '' }
    $serial.WriteLine("PFT1 $token 1 TEST $($Test.ToUpperInvariant())$argument")
    $reply=Wait-Line "^@PFT1 $token 1 OK (.*)$"
    if($reply -ne 'QUEUED'){throw 'Unexpected test acknowledgement'}
    $queued=$true
    $result=Wait-Line "^@PTEST1 $token 1 DONE (.*)$"
    if($Test -eq 'SHUTDOWN'){
        if($result -ne 'POWER COMMIT ACKNOWLEDGED'){throw "Shutdown not confirmed: $result. Inspect recovery status; do not retry automatically."}
        Write-Output "Controller acknowledged shutdown. This does not prove physical power-off, STOP current or wake behavior. Log: $logFull"
    }elseif($ExpectCancellation){
        if($result -ne 'STAGE 2 APP ERROR' -or -not $script:psramCancelled -or -not $script:psramCancelledReturn){
            throw "Expected explicit PSRAM cancellation with clean loader return; received: $result"
        }
        Write-Output "PASS: PSRAM intentionally cancelled with clean loader return. Log: $logFull"
    }else{
        if($result -notin @('STAGE 2 RETURNED','TEST PASSED')){throw "Device test failed: $result"}
        Write-Output "PASS: $Test returned normally on the device. Log: $logFull"
    }
}finally{
    if($opened -and -not $queued -and $serial.IsOpen){
        try{$serial.WriteLine("PFT1 $token 2 CLOSE")}catch{}
    }
    $serial.Dispose();$log.Dispose()
}
