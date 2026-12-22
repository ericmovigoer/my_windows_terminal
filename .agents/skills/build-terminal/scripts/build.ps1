[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',

    [ValidateSet('x64', 'ARM64', 'Win32')]
    [string]$Platform = 'x64',

    [string]$Target = 'Terminal\CascadiaPackage',

    [ValidateRange(1, 32)]
    [int]$ClMpCount = 1,

    [string]$WindowsSdkVersion,

    [switch]$BuildOnly,
    [switch]$PackageOnly,
    [switch]$DryRun,
    [string]$RepoRoot
)

$ErrorActionPreference = 'Stop'

if ($BuildOnly -and $PackageOnly) {
    Write-Error "Cannot specify both -BuildOnly and -PackageOnly."
    exit 1
}

if (-not $RepoRoot) {
    $RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
} else {
    $RepoRoot = (Resolve-Path -LiteralPath $RepoRoot).Path
}

$solutionPath = Join-Path $RepoRoot 'OpenConsole.slnx'
if (-not (Test-Path -LiteralPath $solutionPath -PathType Leaf)) {
    Write-Error "Expected OpenConsole.slnx under repository root: $RepoRoot"
    exit 1
}

if (-not (Test-Path -LiteralPath (Join-Path $RepoRoot 'src\cascadia') -PathType Container)) {
    Write-Error "Safety check failed: expected 'src\cascadia' under $RepoRoot."
    exit 1
}

$packageOutDir = Join-Path $RepoRoot "src\cascadia\CascadiaPackage\bin\$Platform\$Configuration"
$recipePath = Join-Path $packageOutDir 'CascadiaPackage.build.appxrecipe'
$artifactsRoot = Join-Path $RepoRoot 'artifacts'
$artifactAppDir = Join-Path $artifactsRoot "MyWindowsTerminal-$Platform"
$packageScript = Join-Path $RepoRoot 'build\scripts\New-UnpackagedTerminalDistribution.ps1'

function Find-VS2022MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
        throw "vswhere.exe not found at: $vswhere"
    }
    $found = @(& $vswhere -version '[17.0,18.0)' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) })
    if ($found.Count -eq 0) {
        throw "VS2022 MSBuild.exe not found via vswhere."
    }
    return $found[0]
}

function Resolve-WindowsSdk {
    param([string]$RequestedVersion)

    $kitsRoot = (Get-ItemPropertyValue -Path 'HKLM:\Software\Microsoft\Windows Kits\Installed Roots' -Name 'KitsRoot10' -ErrorAction SilentlyContinue)
    if (-not $kitsRoot) {
        $kitsRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\'
    }
    $includeRoot = Join-Path $kitsRoot 'Include'
    if (-not (Test-Path -LiteralPath $includeRoot -PathType Container)) {
        throw "Windows SDK Include directory not found at: $includeRoot"
    }

    if ($RequestedVersion) {
        $makeAppx = Join-Path $kitsRoot "bin\$RequestedVersion\x64\MakeAppx.exe"
        if (-not (Test-Path -LiteralPath (Join-Path $includeRoot $RequestedVersion) -PathType Container)) {
            throw "Requested Windows SDK Include version not found: $RequestedVersion"
        }
        if (-not (Test-Path -LiteralPath $makeAppx -PathType Leaf)) {
            throw "MakeAppx.exe not found for requested SDK version $RequestedVersion at: $makeAppx"
        }
        return [PSCustomObject]@{
            Version      = $RequestedVersion
            MakeAppxPath = $makeAppx
        }
    }

    $available = @(Get-ChildItem -LiteralPath $includeRoot -Directory |
        Where-Object { $_.Name -match '^10\.0\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending)

    # Prefer default repo SDK (10.0.26100.0) if installed, then verified local SDK (10.0.22621.0), then latest usable.
    $ordered = New-Object System.Collections.Generic.List[string]
    foreach ($preferred in @('10.0.26100.0', '10.0.22621.0')) {
        if ($available.Name -contains $preferred) {
            $ordered.Add($preferred)
        }
    }
    foreach ($dir in $available) {
        if (-not $ordered.Contains($dir.Name)) {
            $ordered.Add($dir.Name)
        }
    }

    foreach ($ver in $ordered) {
        $makeAppx = Join-Path $kitsRoot "bin\$ver\x64\MakeAppx.exe"
        if (Test-Path -LiteralPath $makeAppx -PathType Leaf) {
            return [PSCustomObject]@{
                Version      = $ver
                MakeAppxPath = $makeAppx
            }
        }
    }

    throw "No usable Windows 10 SDK (with Include and bin\<ver>\x64\MakeAppx.exe) found under: $kitsRoot"
}

function Test-IsKnownAppxLogoError {
    param([string]$Line)
    if ($Line -notmatch 'Package-Dev\.appxmanifest') {
        return $false
    }
    return (
        ($Line -match 'error APPX1619:' -and $Line -match 'SmallTile\.scale-150\.png') -or
        ($Line -match 'error APPX3207:' -and $Line -match 'LargeTile\.scale-400\.png') -or
        ($Line -match 'error APPX1619:' -and $Line -match 'StoreLogo\.scale-125\.png')
    )
}

function Show-ArtifactSummary {
    param(
        [string]$AppDir,
        [bool]$HadSettings
    )
    Write-Host ""
    Write-Host "Artifact summary ($AppDir):"
    foreach ($rel in @('MyWindowsTerminal.exe', 'TerminalApp.dll', 'resources.pri')) {
        $full = Join-Path $AppDir $rel
        if (Test-Path -LiteralPath $full -PathType Leaf) {
            $item = Get-Item -LiteralPath $full
            Write-Host ("  {0,-24} {1}  {2,10:N0} bytes" -f $rel, $item.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss'), $item.Length)
        } else {
            Write-Warning "Missing expected artifact file: $full"
        }
    }
    $settingsPath = Join-Path $AppDir 'settings'
    $hasSettings = Test-Path -LiteralPath $settingsPath -PathType Container
    Write-Host "  settings/ present:       $hasSettings (existed before: $HadSettings)"
}

$sdk = Resolve-WindowsSdk -RequestedVersion $WindowsSdkVersion
$msbuildPath = $null
if (-not $PackageOnly) {
    $msbuildPath = Find-VS2022MSBuild
}

$pwshPath = $null
if (-not $BuildOnly) {
    $pwshCmd = Get-Command 'pwsh.exe' -ErrorAction SilentlyContinue
    if (-not $pwshCmd) {
        Write-Error "pwsh.exe (PowerShell 7+) is required for New-UnpackagedTerminalDistribution.ps1. Windows PowerShell 5.1 fails in Merge-TerminalAndXamlResources.ps1."
        exit 1
    }
    $pwshPath = $pwshCmd.Source
}

$running = @(Get-Process -Name 'MyWindowsTerminal' -ErrorAction SilentlyContinue)
if (-not $BuildOnly -and $running.Count -gt 0) {
    $ids = ($running | ForEach-Object { $_.Id }) -join ', '
    if ($DryRun) {
        Write-Warning "MyWindowsTerminal.exe is currently running (PID: $ids). Close it before packaging."
    } else {
        Write-Error "MyWindowsTerminal.exe is currently running (PID: $ids). Please close it before packaging to avoid locked files."
        exit 1
    }
}

$msbuildArgs = @(
    $solutionPath,
    "/t:$Target",
    "/p:Configuration=$Configuration",
    "/p:Platform=$Platform",
    "/p:WindowsTargetPlatformVersion=$($sdk.Version)",
    "/p:TargetPlatformVersion=$($sdk.Version)",
    '/p:PreferredToolArchitecture=x64',
    "/p:CL_MPCount=$ClMpCount",
    '/p:BuildInParallel=false',
    '/v:minimal'
)

Write-Host "RepoRoot:        $RepoRoot"
Write-Host "SDK Version:     $($sdk.Version)"
Write-Host "MakeAppx:        $($sdk.MakeAppxPath)"
if (-not $PackageOnly) {
    Write-Host "MSBuild:         $msbuildPath"
    Write-Host "MSBuild Args:    $($msbuildArgs -join ' ')"
}
if (-not $BuildOnly) {
    Write-Host "pwsh:            $pwshPath"
    Write-Host "Recipe:          $recipePath"
    Write-Host "Output Dir:      $artifactAppDir"
}

if ($DryRun) {
    Write-Host "DryRun completed. No build or packaging executed."
    exit 0
}

# Step 1: Build via VS2022 MSBuild
if (-not $PackageOnly) {
    $buildLog = Join-Path $env:TEMP ("mywt-build-{0}.log" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
    Write-Host ""
    Write-Host "Starting MSBuild (log: $buildLog)..."

    $buildLines = New-Object System.Collections.Generic.List[string]
    $prevErrorAction = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    & $msbuildPath @msbuildArgs 2>&1 | ForEach-Object {
        $line = "$_"
        $buildLines.Add($line)
        Write-Host $line
    }
    $msbuildExitCode = $LASTEXITCODE
    $ErrorActionPreference = $prevErrorAction

    $buildLines | Set-Content -LiteralPath $buildLog -Encoding UTF8

    if ($msbuildExitCode -ne 0) {
        $errorLines = @($buildLines | Where-Object {
            $_ -match '(^|[\s:])(?:fatal\s+)?error\s+[A-Z0-9]*\d+:' -or
            $_ -match ':\s*error\s*:'
        })
        $unexpectedErrors = @($errorLines | Where-Object { -not (Test-IsKnownAppxLogoError $_) })

        if ($errorLines.Count -eq 0 -or $unexpectedErrors.Count -gt 0) {
            Write-Host ""
            Write-Host "MSBuild failed with exit code $msbuildExitCode. Log: $buildLog" -ForegroundColor Red
            if ($unexpectedErrors.Count -gt 0) {
                Write-Host "Unexpected errors:" -ForegroundColor Red
                foreach ($err in $unexpectedErrors) {
                    Write-Host "  $err" -ForegroundColor Red
                }
            } else {
                Write-Host "No coded error lines matched; inspect log tail." -ForegroundColor Red
            }
            exit 1
        }

        Write-Host ""
        Write-Warning "MSBuild exited with code $msbuildExitCode due only to the $($errorLines.Count) known Package-Dev.appxmanifest icon validation error(s). Log: $buildLog"
    }

    $requiredOutputs = @(
        $recipePath,
        (Join-Path $packageOutDir 'TerminalApp.dll'),
        (Join-Path $packageOutDir 'MyWindowsTerminal.exe'),
        (Join-Path $packageOutDir 'resources.pri')
    )
    $missingOutputs = @($requiredOutputs | Where-Object { -not (Test-Path -LiteralPath $_ -PathType Leaf) })
    if ($missingOutputs.Count -gt 0) {
        Write-Error ("Build finished without expected output file(s):`n  " + ($missingOutputs -join "`n  "))
        exit 1
    }

    Write-Host "MSBuild outputs verified successfully."
}

# Step 2: Package unpackaged portable distribution with pwsh.exe
if (-not $BuildOnly) {
    if (-not (Test-Path -LiteralPath $recipePath -PathType Leaf)) {
        Write-Error "Appx recipe not found: $recipePath"
        exit 1
    }
    if (-not (Test-Path -LiteralPath $packageScript -PathType Leaf)) {
        Write-Error "Packaging script not found: $packageScript"
        exit 1
    }

    $hadSettings = Test-Path -LiteralPath (Join-Path $artifactAppDir 'settings') -PathType Container

    Write-Host ""
    Write-Host "Packaging portable distribution with pwsh.exe..."
    $pkgArgs = @(
        '-NoProfile',
        '-ExecutionPolicy', 'Bypass',
        '-File', $packageScript,
        '-TerminalRecipe', $recipePath,
        '-Destination', $artifactsRoot,
        '-MakeAppxPath', $sdk.MakeAppxPath
    )
    & $pwshPath @pkgArgs
    if ($LASTEXITCODE -ne 0) {
        Write-Error "New-UnpackagedTerminalDistribution.ps1 failed with exit code $LASTEXITCODE."
        exit 1
    }

    Show-ArtifactSummary -AppDir $artifactAppDir -HadSettings $hadSettings
    if ($hadSettings -and -not (Test-Path -LiteralPath (Join-Path $artifactAppDir 'settings') -PathType Container)) {
        Write-Error "Safety check failed: existing settings/ directory is missing after packaging!"
        exit 1
    }
}

exit 0
