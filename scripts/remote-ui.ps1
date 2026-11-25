#requires -Version 7.4
[CmdletBinding()]
param(
    [ValidatePattern('^COM[0-9]+$')][string]$Port='COM11',
    [Parameter(Mandatory)][ValidateSet('Screenshot','Key','Text','Capabilities')][string]$Action,
    [string]$Key,
    [string]$Text,
    [ValidateRange(0,7)][int]$Modifiers=0,
    [string]$OutputPath,
    [switch]$Force,
    [string]$LogPath='build/remote-ui.log'
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'remote-ui-frame.ps1')
$keys=@{Enter=0x0a;Backspace=0x08;Tab=0x09;Escape=0xb1;Left=0xb4;Up=0xb5;Down=0xb6;Right=0xb7;
    Home=0xd2;End=0xd5;Delete=0xd4;Break=0xd0;F1=0x81;F2=0x82;F3=0x83;F4=0x84;F5=0x85;
    F6=0x86;F7=0x87;F8=0x88;F9=0x89;F10=0x90;Space=0x20}
if($Action -eq 'Key' -and !$keys.ContainsKey($Key)){throw 'Specify a named key, or use -Action Text for printable characters.'}
if($Action -eq 'Text' -and (!$Text -or $Text -match '[^\x20-\x7e]')){throw 'Text accepts printable ASCII only; use named keys for Enter/Tab.'}
if($Action -eq 'Screenshot') {
    if(!$OutputPath){throw 'Screenshot requires OutputPath ending in .png.'}
    $OutputPath=[IO.Path]::GetFullPath($OutputPath)
    if([IO.Path]::GetExtension($OutputPath) -ne '.png'){throw 'Use a .png output path.'}
    if((Test-Path -LiteralPath $OutputPath) -and !$Force){throw 'Output exists; choose a new name or use Force.'}
}
$token=[guid]::NewGuid().ToString('N').Substring(0,8)
if($token -eq '00000000'){$token='00000001'}
$script:sequence=0
$serial=[IO.Ports.SerialPort]::new($Port,115200)
$serial.Encoding=[Text.Encoding]::ASCII
$serial.ReadTimeout=500;$serial.WriteTimeout=3000;$serial.DtrEnable=$true;$serial.NewLine="`n"
$logFull=[IO.Path]::GetFullPath($LogPath)
$null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($logFull))
$log=[IO.StreamWriter]::new($logFull,$true,[Text.UTF8Encoding]::new($false));$log.AutoFlush=$true
function Send-Command([string]$command) {
    $serial.WriteLine(('PUI1 {0} {1:x} {2}' -f $token,$script:sequence,$command))
}
function Read-Reply {
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    $prefix='@PUI1 {0} {1:x} ' -f $token,$script:sequence
    while([DateTime]::UtcNow -lt $deadline) {
        try {$line=$serial.ReadLine().TrimEnd("`r")} catch [TimeoutException] {continue}
        if($line.StartsWith($prefix)) {
            $body=$line.Substring($prefix.Length)
            if($body.StartsWith('ERR ')){throw "Remote UI: $body"}
            return $body
        }
        if($line){$log.WriteLine($line)}
    }
    throw 'Remote UI timed out. Do not retry a key automatically; inspect the screen first.'
}
$opened=$false
try {
    $serial.Open();$serial.DiscardInBuffer();$serial.Write("`n")
    Send-Command 'OPEN'
    if((Read-Reply) -ne 'OK OPEN'){throw 'Unexpected OPEN reply'}
    $opened=$true
    ++$script:sequence;Send-Command 'CAPS'
    $caps=Read-Reply
    if($caps -notin @('OK CAPS SNAP','OK CAPS SNAP KEY')){throw 'Unexpected capability reply'}
    if($Action -in @('Key','Text') -and $caps -ne 'OK CAPS SNAP KEY'){
        throw 'Remote input is disabled in this firmware; screenshots remain available.'
    }
    if($Action -eq 'Capabilities'){Write-Output $caps}
    elseif($Action -eq 'Screenshot') {
        ++$script:sequence;Send-Command 'SNAP'
        $pixels=Read-PicoOsScreenFrame { Read-Reply }
        Add-Type -AssemblyName System.Drawing
        $bitmap=[Drawing.Bitmap]::new(320,320)
        try {
            for($y=0;$y -lt 320;++$y) {for($x=0;$x -lt 320;++$x) {
                $i=($y*320+$x)*3
                $r=$pixels[$i] -band 252;$g=$pixels[$i+1] -band 252;$b=$pixels[$i+2] -band 252
                $bitmap.SetPixel($x,$y,[Drawing.Color]::FromArgb(($r -bor ($r -shr 6)),($g -bor ($g -shr 6)),($b -bor ($b -shr 6))))
            }}
            $null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($OutputPath))
            $bitmap.Save($OutputPath,[Drawing.Imaging.ImageFormat]::Png)
        } finally {$bitmap.Dispose()}
        Write-Output "Verified LCD screenshot: $OutputPath"
    } else {
        $codes=if($Action -eq 'Key'){@($keys[$Key])}else{@($Text.ToCharArray() | ForEach-Object {[int]$_})}
        foreach($code in $codes) {
            ++$script:sequence;Send-Command ('KEY {0:x} {1:x}' -f $code,$Modifiers)
            if((Read-Reply) -ne 'OK KEY' -or (Read-Reply) -ne 'KEY_DONE'){throw 'Tap completion not confirmed'}
        }
        Write-Output "Delivered $($codes.Count) key tap(s)."
    }
    ++$script:sequence;Send-Command 'CLOSE'
    if((Read-Reply) -ne 'OK CLOSED'){throw 'Unexpected CLOSE reply'}
    $opened=$false
} finally {
    if($opened -and $serial.IsOpen) {
        try {++$script:sequence;Send-Command 'CLOSE'} catch {}
    }
    $serial.Dispose();$log.Dispose()
}
