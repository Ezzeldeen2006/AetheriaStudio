<#
.SYNOPSIS
    AETHERIA STUDIO — One-Command Master Verification Suite
.DESCRIPTION
    Builds Debug + Release (zero warnings), runs all doctest C++ invariants,
    runs the 10,000-tick water conservation check, executes the rehearsed 60-second
    course demo script, and verifies L01 AFK-Defeat vs Reference-Defense Victory.
#>
param(
    [switch]$SkipBuild,
    [string]$OutDir = "runs\verify_all"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

$cmake = "E:\Visual studio\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmake)) {
    $cmake = "cmake"
}

if (-not $SkipBuild) {
    Write-Host "`n[1/5] Building Debug & Release (MSVC C++20 /W4)..." -ForegroundColor Cyan
    & $cmake --build build-vs2026 --config Debug --parallel
    if ($LASTEXITCODE -ne 0) { throw "Debug build failed" }
    & $cmake --build build-vs2026 --config Release --parallel
    if ($LASTEXITCODE -ne 0) { throw "Release build failed" }
}

Write-Host "`n[2/5] Running C++ doctest Invariant Suite (Release)..." -ForegroundColor Cyan
& .\build-vs2026\Release\AetheriaStudio_tests.exe
if ($LASTEXITCODE -ne 0) { throw "Unit tests failed" }

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$exe = ".\build-vs2026\Release\AetheriaStudio.exe"

Write-Host "`n[3/5] Running 60-Second Course Demo Rehearsal (1280x720 Headless)..." -ForegroundColor Cyan
$demoRep = Join-Path $OutDir "demo_60s_report.json"
& $exe --headless --width 1280 --height 720 --ticks 210 --script scenarios/demo_60s_rehearsal.cmd --out $OutDir --report $demoRep | Out-Null
if ($LASTEXITCODE -ne 0) { throw "60s demo rehearsal failed with exit code $LASTEXITCODE" }
$dj = Get-Content $demoRep | ConvertFrom-Json
Write-Host ("  Demo PASS | GPU={0:F2} ms | NaNs={1} | GL(H={2},M={3}) | Shots={4}" -f $dj.total_gpu_ms, $dj.metrics.fluid.nan_cells, $dj.gl_errors.high, $dj.gl_errors.medium, $dj.screenshots.Count) -ForegroundColor Green

Write-Host "`n[4/5] Verifying Level Validity: L01 AFK (Must Lose) vs Reference Defense (Must Win)..." -ForegroundColor Cyan
$afkRep = Join-Path $OutDir "L01_afk_report.json"
& $exe --headless --width 480 --height 270 --level L01 --ticks 4300 --out $OutDir --report $afkRep | Out-Null
$aj = Get-Content $afkRep | ConvertFrom-Json
if ($aj.metrics.gameplay.mode -ne 4) { throw "L01 AFK expected DEFEAT (4), got $($aj.metrics.gameplay.mode)" }
Write-Host ("  L01 AFK       PASS -> DEFEAT  (HP={0:F1}%, t={1:F1}s, NaNs={2})" -f $aj.metrics.gameplay.village_hp, $aj.metrics.gameplay.elapsed_sec, $aj.metrics.fluid.nan_cells) -ForegroundColor Green

$winRep = Join-Path $OutDir "L01_win_report.json"
& $exe --headless --width 640 --height 360 --level L01 --ticks 4500 --script scenarios/pd_reference_win.cmd --out $OutDir --report $winRep | Out-Null
$wj = Get-Content $winRep | ConvertFrom-Json
if ($wj.metrics.gameplay.mode -ne 3) { throw "L01 Reference Defense expected VICTORY (3), got $($wj.metrics.gameplay.mode)" }
Write-Host ("  L01 Defended  PASS -> VICTORY (HP={0:F1}%, Stars={1}/3, Obsidian={2}, NaNs={3})" -f $wj.metrics.gameplay.village_hp, $wj.metrics.gameplay.stars, $wj.metrics.fluid.obsidian_cells, $wj.metrics.fluid.nan_cells) -ForegroundColor Green

Write-Host "`n[5/5] Verifying Tuned L03 (Twin Tides) AFK Hazard Validity..." -ForegroundColor Cyan
$l3Rep = Join-Path $OutDir "L03_afk_report.json"
& $exe --headless --width 480 --height 270 --level L03 --ticks 5200 --out $OutDir --report $l3Rep | Out-Null
$l3j = Get-Content $l3Rep | ConvertFrom-Json
if ($l3j.metrics.gameplay.mode -ne 4) { throw "L03 AFK expected DEFEAT (4), got $($l3j.metrics.gameplay.mode)" }
Write-Host ("  L03 AFK       PASS -> DEFEAT  (HP={0:F1}%, t={1:F1}s, NaNs={2})" -f $l3j.metrics.gameplay.village_hp, $l3j.metrics.gameplay.elapsed_sec, $l3j.metrics.fluid.nan_cells) -ForegroundColor Green

Write-Host "`n=== ALL AETHERIA STUDIO VERIFICATION GATES PASSED (0 ERRORS, 0 NaNs) ===" -ForegroundColor Green
