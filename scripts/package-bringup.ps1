[CmdletBinding()]
param(
    [switch]$IncludeFeatures,
    [ValidateSet('storage', 'printing', 'file-exchange', 'combined')]
    [string]$FeatureOnly = ''
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$OutputRoot = Join-Path $ProjectRoot 'outputs'
$null = New-Item -ItemType Directory -Force -Path $OutputRoot

$Kits = @(
    @{ Root = 'sd-bundle'; Image = 'picoos-pico2w.uf2'; Archive = 'PicoOS Stage 1 - First Boot.zip'; Packages =
       @(Get-ChildItem -LiteralPath (Join-Path $ProjectRoot 'apps') -Directory |
          Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'app.toml') }).Count;
       Entries = @('bundle.json', 'scripts') },
    @{ Root = 'stage2-kit'; Image = 'picoos-pico2w-stage2.uf2'; Archive = 'PicoOS Stage 2 - Native Validation.zip'; Packages = 2;
       Entries = @('scripts') },
    @{ Root = 'recovery-validation-kit'; Image = 'picoos-pico2w-recovery-validation.uf2'; Archive = 'PicoOS Recovery Validation.zip'; Packages = 5;
       Entries = @('optional', 'scripts') }
)
if ($FeatureOnly) { $Kits = @() }
if ($IncludeFeatures -or $FeatureOnly) {
    foreach ($Mode in @('storage', 'printing', 'file-exchange', 'combined')) {
        if ($FeatureOnly -and $Mode -ne $FeatureOnly) { continue }
        $Count = if ($Mode -eq 'combined') { 8 } else { 6 }
        $Kits += @{ Root = "validation-$Mode-kit"; Image = "picoos-pico2w-validation-$Mode.uf2";
            Archive = "PicoOS Feature Test - $Mode.zip"; Packages = $Count; Entries = @('scripts') }
    }
}

foreach ($Kit in $Kits) {
    $Source = Join-Path $ProjectRoot "build/$($Kit.Root)"
    $Files = @('README.txt', 'SHA256SUMS', 'docs', 'firmware', 'sdcard') + $Kit.Entries
    $Paths = $Files | ForEach-Object { Join-Path $Source $_ }
    $Archive = Join-Path $OutputRoot $Kit.Archive
    $Candidate = Join-Path $Source $Kit.Archive
    Compress-Archive -LiteralPath $Paths -DestinationPath $Candidate -Force
    $Zip = [IO.Compression.ZipFile]::OpenRead($Candidate)
    try {
        $Entries = @{}
        foreach ($Entry in $Zip.Entries) {
            $Name = $Entry.FullName.Replace('\', '/')
            if ($Entries.ContainsKey($Name)) { throw "Duplicate archive entry $Name." }
            $Entries[$Name] = $Entry
        }
        $BoardImages = @($Entries.Keys | Where-Object { $_ -like 'firmware/*.uf2' })
        $Packages = @($Entries.Keys | Where-Object { $_ -like '*.capp' })
        if ($BoardImages.Count -ne 1 -or
            -not $Entries.ContainsKey("firmware/$($Kit.Image)") -or
            $Packages.Count -ne $Kit.Packages -or
            -not $Entries.ContainsKey('docs/HARDWARE_TEST.md')) {
            throw "Unexpected contents in $Candidate."
        }
        foreach ($Line in Get-Content -LiteralPath (Join-Path $Source 'SHA256SUMS')) {
            $Expected, $Name = $Line -split '  ', 2
            if (-not $Entries.ContainsKey($Name)) { throw "Missing archive entry $Name." }
            $Stream = $Entries[$Name].Open()
            try { $Actual = (Get-FileHash -InputStream $Stream -Algorithm SHA256).Hash }
            finally { $Stream.Dispose() }
            if ($Expected -ne $Actual) { throw "Archive checksum mismatch for $Name." }
        }
    } finally {
        $Zip.Dispose()
    }
    Move-Item -LiteralPath $Candidate -Destination $Archive -Force
    Write-Output "Verified and packaged $Archive"
}
