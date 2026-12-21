<#
.SYNOPSIS
    Installs obs-plexus-blur into C:\ProgramData\obs-studio\plugins\obs-plexus-blur.
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$Dll = Join-Path $Root ".build\msvc\obs-plexus-blur.dll"
$TargetDir = "C:\ProgramData\obs-studio\plugins\obs-plexus-blur"

if (Get-Process obs64 -ErrorAction SilentlyContinue) {
    Write-Error "OBS Studio (obs64.exe) is currently running. Please close OBS Studio first and re-run install.ps1."
    exit 1
}

if (-not $SkipBuild -or -not (Test-Path $Dll)) {
    & (Join-Path $Root "scripts\build.ps1")
    if ($LASTEXITCODE -ne 0) { throw "Build failed" }
}

if (Test-Path $TargetDir) {
    Remove-Item -Recurse -Force $TargetDir
}
New-Item -ItemType Directory -Force -Path (Join-Path $TargetDir "bin\64bit") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $TargetDir "data\locale") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $TargetDir "data\shaders") | Out-Null

Copy-Item -Path $Dll -Destination (Join-Path $TargetDir "bin\64bit\obs-plexus-blur.dll") -Force
Copy-Item -Path (Join-Path $Root "data\locale\en-US.ini") -Destination (Join-Path $TargetDir "data\locale\en-US.ini") -Force
Copy-Item -Path (Join-Path $Root "data\shaders\*.effect") -Destination (Join-Path $TargetDir "data\shaders") -Force

Write-Host "[install] Installed OBS Plexus Blur to $TargetDir"
Get-ChildItem -Path $TargetDir -Recurse -File | Sort-Object FullName | ForEach-Object {
    Write-Host ("    {0} ({1:N0} bytes)" -f $_.FullName, $_.Length)
}
