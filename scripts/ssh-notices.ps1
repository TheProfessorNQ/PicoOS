function Copy-SshNotices([string]$ProjectRoot, [string]$Destination) {
    $Lock = Get-Content -LiteralPath (Join-Path $ProjectRoot 'dependencies.lock.json') -Raw | ConvertFrom-Json
    $SshRoot = Join-Path $ProjectRoot $Lock.local_dependencies.libssh2.install_directory
    $SdkRoot = Join-Path $ProjectRoot $Lock.local_dependencies.pico_sdk.install_directory
    New-Item -ItemType Directory -Path $Destination -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $SshRoot 'COPYING') -Destination (Join-Path $Destination 'libssh2.txt')
    Copy-Item -LiteralPath (Join-Path $SdkRoot 'lib/mbedtls/LICENSE') -Destination (Join-Path $Destination 'mbedtls.txt')
}
