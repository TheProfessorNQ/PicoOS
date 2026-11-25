[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[a-z][a-z0-9-]{1,31}$')]
    [string]$Slug,

    [Parameter(Mandatory = $true)]
    [ValidateLength(1, 32)]
    [string]$Name,

    [ValidateLength(1, 64)]
    [string]$Author = 'PicoOS Developer'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$TemplateRoot = Join-Path $ProjectRoot 'templates\native-app'
$Destination = Join-Path $ProjectRoot ("apps\{0}" -f $Slug)
if (Test-Path -LiteralPath $Destination) {
    throw "Application directory already exists: $Destination"
}

$Uuid = [Guid]::NewGuid().ToString('D').ToLowerInvariant()
$Target = $Slug.Replace('-', '_')
New-Item -ItemType Directory -Path $Destination | Out-Null
Copy-Item -LiteralPath (Join-Path $TemplateRoot 'src') -Destination $Destination -Recurse
Copy-Item -LiteralPath (Join-Path $TemplateRoot 'assets') -Destination $Destination -Recurse
Copy-Item -LiteralPath (Join-Path $TemplateRoot 'CMakeLists.txt') -Destination $Destination
Copy-Item -LiteralPath (Join-Path $TemplateRoot 'app.toml') -Destination $Destination

foreach ($File in @('CMakeLists.txt', 'app.toml', 'src\main.cpp')) {
    $Path = Join-Path $Destination $File
    $Text = [IO.File]::ReadAllText($Path)
    $Text = $Text.Replace('__SLUG__', $Slug).Replace('__TARGET__', $Target)
    $Text = $Text.Replace('__UUID__', $Uuid).Replace('__NAME__', $Name).Replace('__AUTHOR__', $Author)
    [IO.File]::WriteAllText($Path, $Text, [Text.UTF8Encoding]::new($false))
}

Write-Output "Created $Destination"
Write-Output "Application ID: $Uuid"
Write-Output "Build this app with .\scripts\apps.ps1 all -Configuration Release -Slug $Slug"
