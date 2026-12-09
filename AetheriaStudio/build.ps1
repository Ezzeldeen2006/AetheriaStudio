param(
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Debug",
    [switch]$Reconfigure,
    [switch]$Test
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $RepoRoot

# 1. Locate Visual Studio 2026 with C++ workload via vswhere
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe not found at $vswhere. Please verify Visual Studio 2026 installation."
}

$vsPath = & $vswhere -latest -prerelease -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath -or -not (Test-Path $vsPath)) {
    throw "Visual Studio with C++ tools (VC.Tools.x86.x64) not found."
}
Write-Host "[build.ps1] Visual Studio: $vsPath" -ForegroundColor Cyan

# 2. Resolve CMake, Ninja, and bundled vcpkg
$cmakeBin = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
$ninjaBin = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
$bundledVcpkg = Join-Path $vsPath "VC\vcpkg"

if (-not (Test-Path (Join-Path $cmakeBin "cmake.exe"))) {
    throw "CMake not found under $cmakeBin"
}
if (-not $env:VCPKG_ROOT -or -not (Test-Path (Join-Path $env:VCPKG_ROOT "scripts\buildsystems\vcpkg.cmake"))) {
    if (Test-Path (Join-Path $bundledVcpkg "scripts\buildsystems\vcpkg.cmake")) {
        $env:VCPKG_ROOT = $bundledVcpkg
    } else {
        throw "vcpkg toolchain not found. Set VCPKG_ROOT or install Visual Studio's vcpkg component."
    }
}

$env:PATH = "$cmakeBin;$ninjaBin;$env:VCPKG_ROOT;$env:PATH"
Write-Host "[build.ps1] VCPKG_ROOT:    $env:VCPKG_ROOT" -ForegroundColor Cyan
Write-Host "[build.ps1] CMake:         $((& cmake --version | Select-Object -First 1))" -ForegroundColor Cyan

# 3. Configure if build directory missing or -Reconfigure specified
$buildDir = Join-Path $RepoRoot "build-vs2026"
$cacheFile = Join-Path $buildDir "CMakeCache.txt"
if ($Reconfigure -or -not (Test-Path $cacheFile)) {
    Write-Host "[build.ps1] Configuring preset vs2026-x64..." -ForegroundColor Yellow
    & cmake --preset vs2026-x64
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configure failed with exit code $LASTEXITCODE"
    }
}

# 4. Build target configuration
$buildPreset = if ($Config -eq "Release") { "vs2026-x64-release" } else { "vs2026-x64-debug" }
Write-Host "[build.ps1] Building preset $buildPreset..." -ForegroundColor Yellow
& cmake --build --preset $buildPreset --parallel
if ($LASTEXITCODE -ne 0) {
    throw "CMake build failed with exit code $LASTEXITCODE"
}

Write-Host "[build.ps1] Build succeeded ($Config)." -ForegroundColor Green

# 5. Optionally run unit tests
if ($Test) {
    $testExe = Join-Path $buildDir "$Config\AetheriaStudio_tests.exe"
    if (-not (Test-Path $testExe)) {
        throw "Test executable not found at $testExe"
    }
    Write-Host "[build.ps1] Running unit tests: $testExe" -ForegroundColor Yellow
    & $testExe
    if ($LASTEXITCODE -ne 0) {
        throw "Unit tests failed with exit code $LASTEXITCODE"
    }
    Write-Host "[build.ps1] All unit tests passed." -ForegroundColor Green
}
