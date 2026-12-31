# Termi-Rex updater for Windows (PowerShell)
param(
    [string]$Version = "latest"
)
$ErrorActionPreference = "Stop"

$InstallDir = Join-Path $env:LOCALAPPDATA "Termi-Rex\app"
if (-not (Test-Path (Join-Path $InstallDir ".git"))) {
    Write-Host "Termi-Rex installation not found at $InstallDir." -ForegroundColor Yellow
    exit 1
}

git -C $InstallDir fetch --tags --force origin

if ($Version -eq "--list" -or $Version -eq "list") {
    Write-Host "Available versions:" -ForegroundColor Cyan
    git -C $InstallDir tag -l --sort=-v:refname
    exit 0
}

if ($Version -eq "latest") {
    $Latest = git -C $InstallDir tag -l --sort=-v:refname | Select-Object -First 1
    if ($Latest) { $Version = $Latest } else { $Version = "origin/main" }
}

Write-Host "Switching Termi-Rex to $Version..." -ForegroundColor Cyan
git -C $InstallDir checkout --detach $Version

Write-Host "Rebuilding..." -ForegroundColor Cyan
cmake -S $InstallDir -B (Join-Path $InstallDir "build") -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build (Join-Path $InstallDir "build") --config Release --parallel
Write-Host "✓ Updated to $Version" -ForegroundColor Green
