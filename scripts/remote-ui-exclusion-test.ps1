#requires -Version 7.4
# Read-only hardware protocol test. Run only at the launcher, with no other
# serial client connected. Opens/closes sessions; sends no keys or file writes.
[CmdletBinding()]
param([ValidatePattern('^COM[0-9]+$')][string]$Port='COM11')
$ErrorActionPreference='Stop'
$serial=[IO.Ports.SerialPort]::new($Port,115200)
$serial.ReadTimeout=500; $serial.WriteTimeout=3000; $serial.DtrEnable=$true
$serial.NewLine="`n"
$ui=[guid]::NewGuid().ToString('N').Substring(0,8)
$files=[guid]::NewGuid().ToString('N').Substring(0,8)
if($ui -eq '00000000'){$ui='00000001'}
if($files -eq '00000000'){$files='00000002'}
$complete=$false
function Expect([string]$Command,[string]$Reply) {
    $serial.WriteLine($Command)
    $deadline=[DateTime]::UtcNow.AddSeconds(10)
    while([DateTime]::UtcNow -lt $deadline) {
        try {$line=$serial.ReadLine().TrimEnd("`r")} catch [TimeoutException] {continue}
        if($line -eq $Reply){Write-Output "PASS $Reply";return}
        if($line.StartsWith('@PUI1 ') -or $line.StartsWith('@PFT1 ')) {
            throw "Unexpected reply: $line"
        }
    }
    throw 'No response; inspect device state rather than retrying automatically.'
}
try {
    $serial.Open();$serial.DiscardInBuffer();$serial.Write("`n")
    Expect "PUI1 $ui 0 OPEN" "@PUI1 $ui 0 OK OPEN"
    Expect "PFT1 $files 0 OPEN" "@PFT1 $files 0 ERR BUSY"
    Expect "PUI1 $ui 1 CLOSE" "@PUI1 $ui 1 OK CLOSED"
    Expect "PFT1 $files 0 OPEN" "@PFT1 $files 0 OK 512"
    Expect "PUI1 $ui 0 OPEN" "@PUI1 $ui 0 ERR BUSY"
    Expect "PFT1 $files 1 CLOSE" "@PFT1 $files 1 OK CLOSED"
    Expect "PUI1 $ui 0 OPEN" "@PUI1 $ui 0 OK OPEN"
    Expect "PUI1 $ui 1 CLOSE" "@PUI1 $ui 1 OK CLOSED"
    $complete=$true
} finally {
    if(!$complete -and $serial.IsOpen) {
        try {$serial.WriteLine("PUI1 $ui 1 CLOSE");$serial.WriteLine("PFT1 $files 1 CLOSE")} catch {}
    }
    $serial.Dispose()
}
