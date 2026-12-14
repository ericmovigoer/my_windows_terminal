[CmdletBinding()]
param(
    [switch]$DryRun,
    [switch]$IncludePackages,
    [string]$RepoRoot
)

$ErrorActionPreference = 'Stop'

if (-not $RepoRoot) {
    $RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
} else {
    $RepoRoot = (Resolve-Path -LiteralPath $RepoRoot).Path
}

if (-not (Test-Path -LiteralPath (Join-Path $RepoRoot '.git'))) {
    Write-Error "Target path does not appear to be a Git repository root: $RepoRoot"
    exit 1
}

if (-not (Test-Path -LiteralPath (Join-Path $RepoRoot 'src\cascadia'))) {
    Write-Error "Safety check failed: expected 'src\cascadia' under $RepoRoot. This script is specific to my_windows_terminal."
    exit 1
}

$repoRootGit = $RepoRoot -replace '\\', '/'
$gitSafe = @('-c', "safe.directory=$repoRootGit", '-C', $RepoRoot)

function Get-DirectorySizeBytes {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) {
        return 0
    }
    $sum = (Get-ChildItem -LiteralPath $Path -Recurse -Force -File -ErrorAction SilentlyContinue |
        Measure-Object -Property Length -Sum).Sum
    if ($null -eq $sum) { return 0 }
    return [int64]$sum
}

# Collect candidate build artifact directories
$candidates = New-Object System.Collections.Generic.List[string]

foreach ($topDir in @('obj', 'bin')) {
    $full = Join-Path $RepoRoot $topDir
    if (Test-Path -LiteralPath $full -PathType Container) {
        $candidates.Add($topDir)
    }
}

$srcPath = Join-Path $RepoRoot 'src'
if (Test-Path -LiteralPath $srcPath -PathType Container) {
    $srcDirs = Get-ChildItem -LiteralPath $srcPath -Recurse -Directory -Force -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -in @('Generated Files', 'obj', 'bin', 'AppPackages') }
    foreach ($d in $srcDirs) {
        $rel = $d.FullName.Substring($RepoRoot.Length + 1)
        $candidates.Add($rel)
    }
}

if ($IncludePackages) {
    $pkgFull = Join-Path $RepoRoot 'packages'
    if (Test-Path -LiteralPath $pkgFull -PathType Container) {
        $candidates.Add('packages')
    }
}

# Remove nested children if a parent directory is already in the list
$sortedCandidates = $candidates | Sort-Object -Unique
$targets = New-Object System.Collections.Generic.List[string]
foreach ($c in $sortedCandidates) {
    $isNested = $false
    foreach ($existing in $targets) {
        if ($c.StartsWith($existing + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
            $isNested = $true
            break
        }
    }
    if (-not $isNested) {
        $targets.Add($c)
    }
}

if ($targets.Count -eq 0) {
    Write-Output "No matching build artifact directories found."
    if (-not $IncludePackages -and (Test-Path -LiteralPath (Join-Path $RepoRoot 'packages') -PathType Container)) {
        $pkgBytes = Get-DirectorySizeBytes -Path (Join-Path $RepoRoot 'packages')
        Write-Output ("Note: 'packages' exists ({0:N2} MB) and is preserved unless -IncludePackages is passed." -f ($pkgBytes / 1MB))
    }
    $totalNow = Get-DirectorySizeBytes -Path $RepoRoot
    Write-Output ("Current repo total: {0:N2} MB ({1:N2} GB)" -f ($totalNow / 1MB), ($totalNow / 1GB))
    exit 0
}

# Safety check: verify zero Git-tracked files in every candidate directory
$safeTargets = New-Object System.Collections.Generic.List[PSCustomObject]
$blockedTargets = New-Object System.Collections.Generic.List[string]

foreach ($rel in $targets) {
    $gitRel = $rel -replace '\\', '/'
    $tracked = & git @gitSafe ls-files -- "$gitRel"
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Git safety verification failed for '$rel' (exit code $LASTEXITCODE). Aborting without deleting."
        exit 1
    }
    if ($tracked) {
        $blockedTargets.Add($rel)
        continue
    }
    $fullPath = Join-Path $RepoRoot $rel
    $sizeBytes = Get-DirectorySizeBytes -Path $fullPath
    $safeTargets.Add([PSCustomObject]@{
        Path      = $rel
        FullPath  = $fullPath
        SizeBytes = $sizeBytes
        SizeMB    = [math]::Round($sizeBytes / 1MB, 2)
    })
}

if ($blockedTargets.Count -gt 0) {
    Write-Output "WARNING: Skipped directories containing Git-tracked files:"
    $blockedTargets | ForEach-Object { Write-Output "  - $_" }
}

$totalTargetBytes = ($safeTargets | Measure-Object -Property SizeBytes -Sum).Sum
if ($null -eq $totalTargetBytes) { $totalTargetBytes = 0 }

Write-Output ("Mode: {0} | IncludePackages: {1}" -f ($(if ($DryRun) { 'DryRun' } else { 'Delete' }), $IncludePackages.IsPresent))
$safeTargets | Select-Object Path, SizeMB | Sort-Object SizeMB -Descending | Format-Table -AutoSize
Write-Output ("Matched directories: {0} | Total size: {1:N2} MB ({2:N2} GB)" -f $safeTargets.Count, ($totalTargetBytes / 1MB), ($totalTargetBytes / 1GB))

if ($DryRun) {
    if (-not $IncludePackages -and (Test-Path -LiteralPath (Join-Path $RepoRoot 'packages') -PathType Container)) {
        $pkgBytes = Get-DirectorySizeBytes -Path (Join-Path $RepoRoot 'packages')
        Write-Output ("Note: 'packages' exists ({0:N2} MB) and is preserved unless -IncludePackages is passed." -f ($pkgBytes / 1MB))
    }
    exit 0
}

$removed = 0
$failed = New-Object System.Collections.Generic.List[string]
foreach ($item in $safeTargets) {
    try {
        Remove-Item -LiteralPath $item.FullPath -Recurse -Force -ErrorAction Stop
        $removed++
    } catch {
        $failed.Add("$($item.Path): $($_.Exception.Message)")
    }
}

Write-Output ("Removed {0} of {1} directories. Failed: {2}" -f $removed, $safeTargets.Count, $failed.Count)
if ($failed.Count -gt 0) {
    Write-Output "Failures:"
    $failed | ForEach-Object { Write-Output "  - $_" }
}

$artifactsPath = Join-Path $RepoRoot 'artifacts'
if (Test-Path -LiteralPath $artifactsPath -PathType Container) {
    $artBytes = Get-DirectorySizeBytes -Path $artifactsPath
    Write-Output ("Preserved 'artifacts': {0:N2} MB" -f ($artBytes / 1MB))
}

$remainingBytes = Get-DirectorySizeBytes -Path $RepoRoot
Write-Output ("Remaining repo total: {0:N2} MB ({1:N2} GB)" -f ($remainingBytes / 1MB), ($remainingBytes / 1GB))

if ($failed.Count -gt 0) {
    exit 1
}
