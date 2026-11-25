#requires -Version 7.4
[CmdletBinding()]
param([ValidatePattern('^COM[0-9]+$')][string]$Port='COM11',
      [switch]$ExternalListener,
      [string]$LogPath='build/w5500-picocalc-network.log')
$ErrorActionPreference='Stop'
$listener=[Net.Sockets.TcpListener]::new([Net.IPAddress]::Parse('192.168.50.1'),19000)
$serial=[IO.Ports.SerialPort]::new($Port,115200)
$serial.DtrEnable=$true; $serial.ReadTimeout=5; $serial.WriteTimeout=3000; $serial.NewLine="`n"
$client=$null; $stream=$null; $received=0; $passed=$false; $deviceVerified=$false
$logFull=[IO.Path]::GetFullPath($LogPath)
$null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($logFull))
$log=[IO.StreamWriter]::new($logFull,$false,[Text.UTF8Encoding]::new($false)); $log.AutoFlush=$true
function Report([string]$line) {$log.WriteLine($line); Write-Output $line}
try {
    if(!$ExternalListener){$listener.Start()}
    Report "PC endpoint 192.168.50.1:19000; expected peer 192.168.50.2; external=$ExternalListener"
    $serial.Open(); $serial.DiscardInBuffer(); $serial.WriteLine(''); $serial.WriteLine('TCP')
    $deadline=[DateTime]::UtcNow.AddSeconds(75)
    $buffer=[byte[]]::new(127)
    while([DateTime]::UtcNow -lt $deadline) {
        if(!$ExternalListener -and !$client -and $listener.Pending()) {
            $client=$listener.AcceptTcpClient()
            if($client.Client.RemoteEndPoint.Address.ToString() -ne '192.168.50.2'){throw 'Unexpected peer'}
            $client.NoDelay=$true; $stream=$client.GetStream(); $stream.WriteTimeout=3000
            Report "PC accepted $($client.Client.RemoteEndPoint)"
        }
        if($stream -and $stream.DataAvailable) {
            $count=$stream.Read($buffer,0,$buffer.Length)
            if($received+$count -gt 65537){throw 'Excess request bytes'}
            for($i=0;$i -lt $count;$i++) {
                $expected=(($received+$i)*73+19) -band 255
                if($buffer[$i] -ne $expected){throw "Pattern mismatch at byte $($received+$i)"}
                $buffer[$i]=$buffer[$i] -bxor 0xa5
            }
            $stream.Write($buffer,0,$count); $received+=$count
            if($received -eq 65537){Report 'PC verified and transformed all 65537 request bytes'}
        }
        try {$line=$serial.ReadLine().TrimEnd("`r")} catch [TimeoutException] {$line=$null}
        if($line) {
            Report $line
            if($line -eq 'W5500P TCP_BYTES verified=65537 expected=65537 cleanup=0'){$deviceVerified=$true}
            if($line.StartsWith('W5500P DONE ')) {
                $passed=$deviceVerified -and $line -eq 'W5500P DONE result=0 close=0 revoke=0' -and ($ExternalListener -or $received -eq 65537)
                break
            }
        }
    }
    if(!$passed){throw "TCP proof failed/timed out; host verified $received bytes. Do not automatically retry."}
    if($ExternalListener){Report 'Pico PASS; also require native listener PASS and exit 0'}
    else {Report 'PASS: host and Pico independently verified 65537 bytes in each direction'}
} finally {
    if($stream){$stream.Dispose()}; if($client){$client.Dispose()}
    $listener.Stop(); $serial.Dispose(); $log.Dispose()
}
