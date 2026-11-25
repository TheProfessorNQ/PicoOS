function Find-CalcVisualStudioRoot {
    $VsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $VsWhere) {
        $Detected = & $VsWhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationPath
        if ($LASTEXITCODE -eq 0 -and $Detected) {
            return ($Detected | Select-Object -Last 1).Trim()
        }
    }

    foreach ($Edition in 'BuildTools', 'Community', 'Professional', 'Enterprise') {
        $Candidate = Join-Path $env:ProgramFiles "Microsoft Visual Studio\2022\$Edition"
        if (Test-Path -LiteralPath (Join-Path $Candidate 'VC\Auxiliary\Build\vcvars64.bat')) {
            return $Candidate
        }
    }
    return $null
}

function Find-CalcCMake([string]$VisualStudioRoot) {
    $Command = Get-Command cmake -ErrorAction SilentlyContinue
    if ($Command) {
        return $Command.Source
    }
    if ($VisualStudioRoot) {
        $Candidate = Join-Path $VisualStudioRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
        if (Test-Path -LiteralPath $Candidate) {
            return $Candidate
        }
    }
    throw 'CMake 3.24 or newer was not found. Install CMake or Visual Studio 2022 CMake tools.'
}

function Find-CalcNinja([string]$VisualStudioRoot) {
    $Command = Get-Command ninja -ErrorAction SilentlyContinue
    if ($Command) {
        return $Command.Source
    }
    if ($VisualStudioRoot) {
        $Candidate = Join-Path $VisualStudioRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
        if (Test-Path -LiteralPath $Candidate) {
            return $Candidate
        }
    }
    throw 'Ninja was not found. Install Ninja or Visual Studio 2022 CMake tools.'
}

function Import-CalcVisualStudioEnvironment([string]$VisualStudioRoot) {
    if (Get-Command cl -ErrorAction SilentlyContinue) {
        return
    }
    if (-not $VisualStudioRoot) {
        throw 'Visual Studio 2022 C++ build tools were not found.'
    }

    $DeveloperBatch = Join-Path $VisualStudioRoot 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path -LiteralPath $DeveloperBatch)) {
        throw "Visual Studio developer environment is missing: $DeveloperBatch"
    }

    $EnvironmentLines = & $env:COMSPEC /d /s /c "`"$DeveloperBatch`" >nul && set"
    if ($LASTEXITCODE -ne 0) {
        throw "Visual Studio developer environment failed with exit code $LASTEXITCODE."
    }

    $DeveloperPath = $null
    foreach ($Line in $EnvironmentLines) {
        $Separator = $Line.IndexOf('=')
        if ($Separator -gt 0) {
            $Name = $Line.Substring(0, $Separator)
            $Value = $Line.Substring($Separator + 1)
            if ($Name -ceq 'PATH') {
                $DeveloperPath = $Value
            } elseif ($Name -ine 'PATH') {
                Set-Item -Path ("Env:{0}" -f $Name) -Value $Value
            }
        }
    }
    if ($DeveloperPath) {
        $env:PATH = $DeveloperPath
    }
}
