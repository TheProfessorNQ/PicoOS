# Pure screenshot decoder, shared by the serial client and malformed-frame tests.
# No image is returned until every ordered segment and the final digest pass.
function Read-PicoOsScreenFrame([scriptblock]$ReadReply) {
    if ((& $ReadReply) -cne 'BEGIN 320 320 RGB666') {
        throw 'Unsupported screenshot dimensions/format'
    }
    $pixels = [byte[]]::new(320 * 320 * 3)
    for ($y = 0; $y -lt 320; ++$y) {
        for ($part = 0; $part -lt 4; ++$part) {
            $line = & $ReadReply
            if ($line -cnotmatch '^ROW (\d{1,3}) ([0-3]) ([0-9a-f]{480})$' -or
                [int]$Matches[1] -ne $y -or [int]$Matches[2] -ne $part) {
                throw "Missing/corrupt screenshot row $y part $part"
            }
            [Convert]::FromHexString($Matches[3]).CopyTo($pixels, $y * 960 + $part * 240)
        }
    }
    $expected = 'END ' + [Convert]::ToHexString(
        [Security.Cryptography.SHA256]::HashData($pixels)).ToLowerInvariant()
    if ((& $ReadReply) -cne $expected -or (& $ReadReply) -cne 'OK SNAP') {
        throw 'Screenshot checksum/completion mismatch'
    }
    return ,$pixels
}
