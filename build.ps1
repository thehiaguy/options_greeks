# Build the pricing engine with a MinGW-w64 g++ (no make/cmake required).
#
#   ./build.ps1            # build app + tests into ./bin
#   ./build.ps1 -Test      # build, then run the test suite
#   ./build.ps1 -Run       # build, then print a snapshot frame
#   ./build.ps1 -Compiler C:\path\to\g++.exe
#
# The toolchain's bin directory is prepended to PATH so the compiler driver can
# load its own DLLs (the usual gotcha when invoking MSYS2 g++ from PowerShell).
param(
    [switch]$Test,
    [switch]$Run,
    [string]$Compiler = "",
    [string]$Std = "c++20"
)
$ErrorActionPreference = 'Stop'

if (-not $Compiler) {
    $candidates = @(
        "C:\msys64\ucrt64\bin\g++.exe",
        "C:\msys64\mingw64\bin\g++.exe",
        "C:\mingw64\bin\g++.exe"
    )
    foreach ($c in $candidates) { if (Test-Path $c) { $Compiler = $c; break } }
    if (-not $Compiler) {
        $gc = Get-Command g++ -ErrorAction SilentlyContinue
        if ($gc) { $Compiler = $gc.Source }
    }
}
if (-not $Compiler -or -not (Test-Path $Compiler)) {
    throw "No g++ found. Install MinGW-w64 or pass -Compiler <path-to-g++.exe>."
}

$root = $PSScriptRoot
$binDir = Join-Path $root "bin"
New-Item -ItemType Directory -Force -Path $binDir | Out-Null

# Let the driver find cc1plus's DLLs.
$env:Path = (Split-Path $Compiler) + ";" + $env:Path

# -static bundles libstdc++/libgcc/libwinpthread so the exe runs without the
# MinGW runtime DLLs on PATH (portable demo binary).
$flags = @("-std=$Std", "-O2", "-Wall", "-Wextra", "-static",
           "-I", (Join-Path $root "include"))

$core = @(
    "src/math.cpp", "src/black_scholes.cpp", "src/binomial.cpp",
    "src/monte_carlo.cpp", "src/implied_vol.cpp", "src/pricer.cpp",
    "src/feed.cpp", "src/terminal.cpp"
) | ForEach-Object { Join-Path $root $_ }

$appExe = Join-Path $binDir "option_greeks.exe"
$testExe = Join-Path $binDir "og_tests.exe"

Write-Host "Compiler: $Compiler" -ForegroundColor Cyan
Write-Host "Building option_greeks.exe ..." -ForegroundColor Cyan
& $Compiler @flags @core (Join-Path $root "src/main.cpp") -o $appExe
if ($LASTEXITCODE -ne 0) { throw "app build failed ($LASTEXITCODE)" }

Write-Host "Building og_tests.exe ..." -ForegroundColor Cyan
$testSrc = Get-ChildItem (Join-Path $root "tests") -Filter *.cpp | ForEach-Object { $_.FullName }
& $Compiler @flags "-I" (Join-Path $root "tests") @core @testSrc -o $testExe
if ($LASTEXITCODE -ne 0) { throw "test build failed ($LASTEXITCODE)" }

Write-Host "Build OK -> $binDir" -ForegroundColor Green

if ($Test) {
    Write-Host "`nRunning tests..." -ForegroundColor Cyan
    & $testExe
    if ($LASTEXITCODE -ne 0) { throw "tests failed ($LASTEXITCODE)" }
}
if ($Run) {
    Write-Host "`nSnapshot:" -ForegroundColor Cyan
    & $appExe --snapshot
}
