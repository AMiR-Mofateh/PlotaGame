# Collects PlotaGame.exe, plota-server.exe and every runtime dependency (Qt DLLs,
# plugins, translations, MinGW runtime) into a self-contained folder, then runs the
# built-in smoke test from that folder with a clean PATH to prove it is complete.
#
# Usage: scripts/deploy-windows.ps1 -BuildDir build -OutDir dist/PlotaGame
param(
    [Parameter(Mandatory = $true)][string]$BuildDir,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [switch]$SkipSmokeTest
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path

Copy-Item (Join-Path $BuildDir "PlotaGame.exe") $OutDir
Copy-Item (Join-Path $BuildDir "plota-server.exe") $OutDir

$windeployqt = Get-Command windeployqt -ErrorAction Stop
& $windeployqt.Source --release --compiler-runtime --no-opengl-sw --no-system-d3d-compiler `
    --no-system-dxc-compiler --no-ffmpeg --no-quick-import --translations fa,en `
    --skip-plugin-types "qmltooling,generic,networkinformation,tls" `
    (Join-Path $OutDir "PlotaGame.exe") (Join-Path $OutDir "plota-server.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE" }

# Documentation and licences shipped with the binaries.
Copy-Item (Join-Path $root "README.md") $OutDir
Copy-Item (Join-Path $root "THIRD_PARTY_NOTICES.md") $OutDir
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "licenses") | Out-Null
Copy-Item (Join-Path $root "assets/fonts/OFL.txt") (Join-Path $OutDir "licenses/Vazirmatn-OFL.txt")

$files = Get-ChildItem -Recurse -File $OutDir
$sizeMb = [math]::Round((($files | Measure-Object -Property Length -Sum).Sum) / 1MB, 1)
Write-Host "Deployed $($files.Count) files ($sizeMb MB) to $OutDir"

if (-not $SkipSmokeTest) {
    # Run with a minimal PATH so a missing DLL cannot be picked up from the toolchain.
    $savedPath = $env:PATH
    $savedPlatform = $env:QT_QPA_PLATFORM
    try {
        # The smoke test keeps its windows off-screen (Qt::WA_DontShowOnScreen) and uses the
        # native platform plugin, i.e. exactly what is shipped.
        $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
        Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
        $out = Join-Path ([System.IO.Path]::GetTempPath()) "plota-smoke-out.txt"
        $err = Join-Path ([System.IO.Path]::GetTempPath()) "plota-smoke-err.txt"
        $p = Start-Process -FilePath (Join-Path $OutDir "PlotaGame.exe") -ArgumentList "--smoke-test" `
            -NoNewWindow -Wait -PassThru -RedirectStandardOutput $out -RedirectStandardError $err
        Get-Content $out
        Get-Content $err
        if ($p.ExitCode -ne 0) { throw "Smoke test of the deployed app failed (exit code $($p.ExitCode))" }
        $p = Start-Process -FilePath (Join-Path $OutDir "plota-server.exe") -ArgumentList "--version" `
            -NoNewWindow -Wait -PassThru -RedirectStandardOutput $out -RedirectStandardError $err
        Get-Content $out
        if ($p.ExitCode -ne 0) { throw "plota-server --version failed (exit code $($p.ExitCode))" }
    } finally {
        $env:PATH = $savedPath
        $env:QT_QPA_PLATFORM = $savedPlatform
    }
}
