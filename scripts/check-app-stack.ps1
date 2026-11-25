[CmdletBinding()]
param([Parameter(Mandatory)][string]$BuildDirectory, [string]$Slug)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
# Native ABI calls execute on the app's stack. Keep a basic 8 KiB allowance
# beyond the entry frame and largest other project frame for nested SDK/OS calls.
# This is a floor, not a whole-program call-graph or recursion proof.
$Headroom = 8KB
foreach ($Folder in Get-ChildItem -LiteralPath (Join-Path $ProjectRoot 'apps') -Directory) {
    if ($Slug -and $Folder.Name -ne $Slug) { continue }
    $Manifest = Join-Path $Folder.FullName 'app.toml'
    if (-not (Test-Path -LiteralPath $Manifest)) { continue }
    $Match = [regex]::Match([IO.File]::ReadAllText($Manifest), '(?m)^stack_bytes\s*=\s*(\d+)')
    if (-not $Match.Success) { throw "Missing stack budget for $($Folder.Name)." }
    $Budget = [int]$Match.Groups[1].Value
    $Entry = 0
    $Helper = 0
    $FoundEntry = $false
    $Found = $false
    foreach ($Variant in @('device', 'sram_device')) {
        $Root = Join-Path $BuildDirectory "CMakeFiles/picoos_$($Folder.Name)_$Variant.dir"
        if (-not (Test-Path -LiteralPath $Root)) { continue }
        foreach ($Report in Get-ChildItem -LiteralPath $Root -Recurse -Filter '*.su') {
            foreach ($Line in Get-Content -LiteralPath $Report.FullName) {
                $Parts = $Line -split "`t"
                if ($Parts.Count -ne 3) { continue }
                $Found = $true
                if ($Parts[2] -ne 'static' -and $Parts[2] -ne 'dynamic,bounded') {
                    throw "Unbounded app stack frame in $($Folder.Name): $Line"
                }
                if ($Parts[0] -match '\bcalc_main(?:\(|$)' -and $Parts[0] -notmatch '::<lambda') {
                    $FoundEntry = $true
                    $Entry = [Math]::Max($Entry, [int]$Parts[1])
                } else {
                    $Helper = [Math]::Max($Helper, [int]$Parts[1])
                }
            }
        }
    }
    if (-not $Found -or -not $FoundEntry) { throw "Missing Arm stack/entry reports for $($Folder.Name)." }
    if ($Entry + $Helper + $Headroom -gt $Budget) {
        throw "App stack budget too small for $($Folder.Name): entry $Entry + helper $Helper + $Headroom call headroom > $Budget."
    }
    Write-Output "App stack: $($Folder.Name) entry $Entry + helper $Helper + $Headroom headroom <= $Budget bytes"
}
