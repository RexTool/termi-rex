# Termi-Rex guided installer for Windows (PowerShell)
$ErrorActionPreference = "Stop"

$RepoUrl = if ($env:TERMI_REX_REPO) { $env:TERMI_REX_REPO } else { "https://github.com/RexTool/termi-rex.git" }
$DefaultInstallDir = Join-Path $env:LOCALAPPDATA "Termi-Rex\app"
$DefaultDataDir = Join-Path $env:LOCALAPPDATA "Termi-Rex\data"

Write-Host "╭────────────────────────────────────────────────────╮" -ForegroundColor Cyan
Write-Host "│  ◈ TERMI-REX INSTALLER (Windows)                   │" -ForegroundColor Green
Write-Host "│  Minimal, guided setup — only what you need.       │" -ForegroundColor DarkGray
Write-Host "╰────────────────────────────────────────────────────╯" -ForegroundColor Cyan
Write-Host ""

$InstallDir = Read-Host "› Where should Termi-Rex be installed? [$DefaultInstallDir]"
if ([string]::IsNullOrWhiteSpace($InstallDir)) { $InstallDir = $DefaultInstallDir }

$DataDir = Read-Host "› Where should your notes & SQLite DB be stored? [$DefaultDataDir]"
if ([string]::IsNullOrWhiteSpace($DataDir)) { $DataDir = $DefaultDataDir }

Write-Host "`n[1/4] Checking required dependencies..." -ForegroundColor Magenta
$Missing = @()
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) { $Missing += "CMake" }
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { $Missing += "Git" }
if (-not (Get-Command g++ -ErrorAction SilentlyContinue) -and -not (Get-Command cl -ErrorAction SilentlyContinue)) {
    $Missing += "C++23 Compiler (MSVC or MinGW-w64)"
}

if ($Missing.Count -gt 0) {
    Write-Host "! Missing: $($Missing -join ', ')" -ForegroundColor Yellow
    if (Get-Command winget -ErrorAction SilentlyContinue) {
        $InstallDeps = Read-Host "› Install Git & CMake with winget? [Y/n]"
        if ($InstallDeps -notmatch '^[Nn]$') {
            winget install --id Git.Git -e --source winget
            winget install --id Kitware.CMake -e --source winget
        }
    } else {
        Write-Host "Please install the missing tools and re-run this script." -ForegroundColor Yellow
        exit 1
    }
} else {
    Write-Host "✓ Dependencies ready." -ForegroundColor Green
}

Write-Host "`n[2/4] Downloading minimal source (shallow clone)..." -ForegroundColor Magenta
New-Item -ItemType Directory -Force -Path (Split-Path $InstallDir -Parent) | Out-Null
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null
if (Test-Path (Join-Path $InstallDir ".git")) {
    git -C $InstallDir pull --ff-only
} else {
    git clone --depth 1 $RepoUrl $InstallDir
}

Write-Host "`n[3/4] Building Termi-Rex (Release)..." -ForegroundColor Magenta
cmake -S $InstallDir -B (Join-Path $InstallDir "build") -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build (Join-Path $InstallDir "build") --config Release --parallel

$BinCandidates = @(
    (Join-Path $InstallDir "build\bin\app.exe"),
    (Join-Path $InstallDir "build\bin\Release\app.exe")
)
$ExePath = $BinCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $ExePath) {
    Write-Host "! Built binary not found." -ForegroundColor Yellow
    exit 1
}

Write-Host "✓ Built binary: $ExePath" -ForegroundColor Green
Write-Host "`n[4/4] First-time configuration" -ForegroundColor Magenta
$RunSetup = Read-Host "› Run interactive setup wizard now? [Y/n]"
if ($RunSetup -notmatch '^[Nn]$') {
    & $ExePath --setup --db (Join-Path $DataDir "notes.db")
} else {
    Write-Host "✓ Done! Run '$ExePath --setup' anytime to configure." -ForegroundColor Green
}
