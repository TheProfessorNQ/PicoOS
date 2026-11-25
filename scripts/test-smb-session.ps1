[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Source = [IO.File]::ReadAllText((Join-Path $Root 'firmware/src/app/smb_client.cpp'))
$Extract = ''
foreach ($Name in @('connect','test')) {
    $Match = [regex]::Match($Source, ('CalcResult SmbClient::'+$Name+'\([^;{]*\)\s*\{'))
    if (!$Match.Success) { throw "Missing SmbClient::$Name" }
    $Depth = 1; $End = $Match.Index + $Match.Length
    while ($Depth -gt 0 -and $End -lt $Source.Length) {
        if ($Source[$End] -eq '{') { ++$Depth }
        if ($Source[$End] -eq '}') { --$Depth }
        ++$End
    }
    if ($Depth -ne 0) { throw 'Unbalanced SMB function' }
    $Extract += $Source.Substring($Match.Index,$End-$Match.Index)+"`n"
}
$Output = Join-Path $Root 'build/smb-session-test'
$null = New-Item -ItemType Directory -Force -Path $Output
[IO.File]::WriteAllText((Join-Path $Output 'smb_session_extract.hpp'), $Extract)
. (Join-Path $PSScriptRoot 'visual-studio.ps1')
Import-CalcVisualStudioEnvironment (Find-CalcVisualStudioRoot)
& cl.exe /nologo /EHsc /std:c++20 /W4 /WX "/I$Output" "/I$Root/sdk/include" `
    "$Root/tests/host/test_smb_session.cpp" "$Root/sdk/src/share_catalog.cpp" `
    "/Fo$Output/" "/Fe$Output/check.exe"
if ($LASTEXITCODE) { throw 'SMB session test compilation failed.' }
& (Join-Path $Output 'check.exe')
if ($LASTEXITCODE) { throw 'SMB session test failed.' }
