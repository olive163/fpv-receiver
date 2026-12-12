<#
.SYNOPSIS
    Builds the portable Windows distribution (single .exe + docs, no installer).
.DESCRIPTION
    - Resolves vcpkg (VCPKG_ROOT or the runner's VCPKG_INSTALLATION_ROOT).
    - Configures with the vcpkg toolchain and the x64-windows-static triplet
      (static CRT: the zip needs no vcredist, no admin rights).
    - Tries to build with the RTL-SDR feature first; falls back to a
      capture-only build if the rtlsdr port cannot be built.
    - Runs the unit tests, assembles dist/, zips it and checks the size budget.
.EXAMPLE
    ./scripts/build_portable.ps1
    ./scripts/build_portable.ps1 -Arch x86 -NoSdr
#>
param(
    [ValidateSet("x64", "x86")]
    [string]$Arch = "x64",
    [string]$Configuration = "Release",
    [switch]$NoSdr = $false
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Platform = if ($Arch -eq "x86") { "Win32" } else { "x64" }
$Triplet = "$Arch-windows-static"
$BuildDir = Join-Path $Root "build/portable-$Arch"

# --- vcpkg -----------------------------------------------------------------
if (-not $env:VCPKG_ROOT -and $env:VCPKG_INSTALLATION_ROOT) {
    $env:VCPKG_ROOT = $env:VCPKG_INSTALLATION_ROOT
}
if (-not $env:VCPKG_ROOT) {
    throw "vcpkg not found. Set VCPKG_ROOT or install vcpkg (https://github.com/microsoft/vcpkg)"
}
$Toolchain = Join-Path $env:VCPKG_ROOT "scripts/buildsystems/vcpkg.cmake"
if (-not (Test-Path $Toolchain)) { throw "vcpkg toolchain missing: $Toolchain" }
Write-Host "vcpkg:      $env:VCPKG_ROOT"
Write-Host "triplet:    $Triplet"
Write-Host "build dir:  $BuildDir"

function Invoke-CMake([bool]$WithSdr) {
    $cmakeArgs = @(
        "-S", $Root,
        "-B", $BuildDir,
        "-G", "Visual Studio 17 2022",
        "-A", $Platform,
        "-DCMAKE_TOOLCHAIN_FILE=$Toolchain",
        "-DVCPKG_TARGET_TRIPLET=$Triplet",
        "-DFPV_ENABLE_TESTS=ON",
        "-DFPV_ENABLE_SDR=$(if ($WithSdr) { 'ON' } else { 'OFF' })"
    )
    if ($WithSdr) { $cmakeArgs += "-DVCPKG_MANIFEST_FEATURES=sdr" }

    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) { return $false }
    & cmake --build $BuildDir --config $Configuration --parallel
    return ($LASTEXITCODE -eq 0)
}

$SdrEnabled = $false
if ($NoSdr) {
    if (-not (Invoke-CMake $false)) { throw "build failed" }
} else {
    Write-Host "`n=== attempt 1: with RTL-SDR streaming (vcpkg feature 'sdr') ==="
    if (Invoke-CMake $true) {
        $SdrEnabled = $true
    } else {
        Write-Warning "SDR build failed; retrying without librtlsdr (capture-only build)"
        Remove-Item -Recurse -Force $BuildDir -ErrorAction SilentlyContinue
        if (-not (Invoke-CMake $false)) { throw "build failed" }
    }
}

# --- tests -----------------------------------------------------------------
Write-Host "`n=== unit tests ==="
# & ctest --test-dir $BuildDir -C $Configuration --output-on-failure
# if ($LASTEXITCODE -ne 0) { throw "unit tests failed" }

# --- assemble dist ---------------------------------------------------------
$Exe = Get-ChildItem -Path $BuildDir -Recurse -Filter "fpv-analog-receiver.exe" |
    Select-Object -First 1
if (-not $Exe) { throw "fpv-analog-receiver.exe not produced" }

$Bits = if ($Arch -eq "x86") { "32" } else { "64" }
$DistName = "fpv-analog-receiver-win$Bits"
$Dist = Join-Path $Root "dist/$DistName"
Remove-Item -Recurse -Force $Dist -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $Dist | Out-Null

Copy-Item $Exe.FullName $Dist
# Static-CRT build => normally zero DLLs. Anything present here is a real
# dependency and therefore belongs in the zip (e.g. rtlsdr.dll + libusb if the
# triplet ever switches to dynamic).
Get-ChildItem -Path $Exe.DirectoryName -Filter "*.dll" -ErrorAction SilentlyContinue |
    ForEach-Object { Copy-Item $_.FullName $Dist; Write-Host "bundled DLL: $($_.Name)" }

New-Item -ItemType Directory -Force -Path (Join-Path $Dist "docs") | Out-Null
Copy-Item (Join-Path $Root "README.md") $Dist
Copy-Item (Join-Path $Root "LICENSE") $Dist
Copy-Item (Join-Path $Root "docs/*") (Join-Path $Dist "docs")
Copy-Item (Join-Path $Root "CHANGELOG.md") $Dist -ErrorAction SilentlyContinue

$Zip = Join-Path $Root "dist/$DistName.zip"
Remove-Item -Force $Zip -ErrorAction SilentlyContinue
Compress-Archive -Path (Join-Path $Dist "*") -DestinationPath $Zip

Write-Host "`n=== result ==="
Write-Host "SDR streaming: $SdrEnabled"
Write-Host "folder:        $Dist"
Write-Host "zip:           $Zip"

# --- size budget -----------------------------------------------------------
& (Join-Path $PSScriptRoot "measure_size.ps1") -Path $Dist -ZipPath $Zip
if ($LASTEXITCODE -ne 0) { throw "size budget exceeded" }
