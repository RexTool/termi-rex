# Termi-Rex uninstaller for Windows (PowerShell)
$ErrorActionPreference = "Stop"

$InstallDir = Join-Path $env:LOCALAPPDATA "Termi-Rex\app"
$DataDir = Join-Path $env:LOCALAPPDATA "Termi-Rex\data"
$ConfigDir = Join-Path $env:USERPROFILE ".config\termi-rex"

if (Test-Path $InstallDir) {
    Remove-Item -Recurse -Force $InstallDir
    Write-Host "✓ Removed $InstallDir" -ForegroundColor Green
}

if (Test-Path $ConfigDir) {
    $DelCfg = Read-Host "› Delete your config ($ConfigDir)? [y/N]"
    if ($DelCfg -match '^[Yy]$') {
        Remove-Item -Recurse -Force $ConfigDir
        Write-Host "✓ Removed $ConfigDir" -ForegroundColor Green
    }
}

$DbPath = Join-Path $DataDir "notes.db"
if (Test-Path $DbPath) {
    $DelNotes = Read-Host "› Delete your saved notes ($DbPath)? [y/N]"
    if ($DelNotes -match '^[Yy]$') {
        Remove-Item -Recurse -Force $DataDir
        Write-Host "✓ Removed $DataDir" -ForegroundColor Green
    }
}

Write-Host "✓ Termi-Rex uninstalled." -ForegroundColor Green
