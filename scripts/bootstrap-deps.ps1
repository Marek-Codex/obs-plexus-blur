<#
.SYNOPSIS
    Seeds .deps\obs (OBS 33 headers + import libs) from a sibling plugin workspace. No Qt6 required!
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$DepsDir = Join-Path $RepoRoot ".deps"
$ParentDir = Split-Path -Parent $RepoRoot

if (Test-Path (Join-Path $DepsDir "obs\include\obs.h")) {
    Write-Host "[bootstrap] .deps\obs already present."
    exit 0
}

$Candidates = @(
    (Join-Path $ParentDir "obs-stinger-studio\.deps\obs"),
    (Join-Path $ParentDir "obs-health\.deps\obs"),
    (Join-Path $ParentDir "obs-autoconfig\.deps\obs"),
    (Join-Path $ParentDir "laminar\.deps\obs")
)

foreach ($SiblingObs in $Candidates) {
    if (Test-Path (Join-Path $SiblingObs "include\obs.h")) {
        Write-Host "[bootstrap] Copying OBS 33 deps from $SiblingObs..."
        New-Item -ItemType Directory -Force -Path $DepsDir | Out-Null
        Copy-Item -Path $SiblingObs -Destination (Join-Path $DepsDir "obs") -Recurse -Force
        Write-Host "[bootstrap] Seeded .deps\obs successfully."
        exit 0
    }
}

throw "No sibling .deps\obs directory found."
