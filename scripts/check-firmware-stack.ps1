[CmdletBinding()]
param([Parameter(Mandatory)][string]$BuildDirectory)

$ErrorActionPreference = 'Stop'
# Individual frame limits complement (but do not replace) call-chain review
# and runtime high-water measurements. The shell owns a 16 KiB FreeRTOS stack.
$Checks = @(
    @{ File = 'src/main.cpp.su'; Function = 'int picoos_shell_main()'; Limit = 2048 },
    @{ File = 'src/app/flash_store.cpp.su'; Function = 'commit_flash_store('; Limit = 1024 },
    @{ File = 'src/app/flash_store.cpp.su'; Function = 'load_flash_store('; Limit = 1024 },
    @{ File = 'src/app/loader.cpp.su'; Function = 'scan_compaction_sources('; Limit = 128 },
    @{ File = 'src/app/loader.cpp.su'; Function = 'Loader::compact_pins('; Limit = 1536 },
    @{ File = 'src/app/loader.cpp.su'; Function = 'Loader::pin('; Limit = 1536 },
    @{ File = 'src/app/loader.cpp.su'; Function = 'Loader::prepare('; Limit = 1536 },
    @{ File = 'src/app/launcher.cpp.su'; Function = 'Launcher::handle_pin_manager('; Limit = 512 },
    @{ File = 'src/app/cache.cpp.su'; Function = 'install_cache_payload('; Limit = 4608 },
    @{ File = 'src/app/cache.cpp.su'; Function = 'read_valid_cache('; Limit = 4096 },
    @{ File = 'src/app/cache.cpp.su'; Function = '::install_cache('; Limit = 512 },
    @{ File = 'src/app/catalog.cpp.su'; Function = 'audit_directory('; Limit = 768 },
    @{ File = 'src/app/catalog.cpp.su'; Function = 'Catalog::scan_page('; Limit = 4096 },
    @{ File = 'src/app/launcher.cpp.su'; Function = 'Launcher::load_page('; Limit = 256 },
    @{ Leaf = 'package_validator.cpp.su'; Function = 'validate_package_stream('; Limit = 4096 }
)
foreach ($Check in $Checks) {
    if ($Check.Leaf) {
        $Candidates = @(Get-ChildItem -LiteralPath (Join-Path $BuildDirectory 'CMakeFiles/picoos.dir') -Recurse -Filter $Check.Leaf)
        if ($Candidates.Count -ne 1) { throw "Expected one stack report for $($Check.Leaf)." }
        $Path = $Candidates[0].FullName
    } else { $Path = Join-Path $BuildDirectory "CMakeFiles/picoos.dir/$($Check.File)" }
    if (-not (Test-Path -LiteralPath $Path)) { throw "Missing Arm stack report: $Path" }
    $Found = $false
    foreach ($Line in Get-Content -LiteralPath $Path) {
        $Parts = $Line -split "`t"
        if ($Parts.Count -ne 3 -or -not $Parts[0].Contains($Check.Function)) { continue }
        $Found = $true
        $Bytes = [int]$Parts[1]
        if ($Bytes -gt $Check.Limit -or $Parts[2] -ne 'static') {
            throw "Arm stack budget exceeded: $($Check.Function) uses $Bytes bytes ($($Parts[2])), limit $($Check.Limit)."
        }
        Write-Output "Arm stack: $($Check.Function) $Bytes / $($Check.Limit) bytes"
    }
    if (-not $Found) { throw "Missing stack frame for $($Check.Function) in $Path" }
}
