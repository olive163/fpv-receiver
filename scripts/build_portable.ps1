<#
.SYNOPSIS
    Builds the portable Windows distribution (single .exe + docs, no installer).
#>
param(
    [ValidateSet("x64", "x86")]
    [string]$Arch = "x64",
    [string]$Configuration = "Release",
    [switch]$NoSdr = $false
)

$ErrorActionPreference = "Continue"
$Root = Split-Path -Parent $PSScriptRoot
$Platform = if ($Arch -eq "x86") { "Win32" } else { "x64" }
$Triplet = "$Arch-windows-static"
$BuildDir = Join-Path $Root "build/portable-$Arch"

# --- vcpkg -----------------------------------------------------------------
if (-not $env:VCPKG_ROOT -and $env:VCPKG_INSTALLATION_ROOT) {
    $env:VCPKG_ROOT = $env:VCPKG_INSTALLATION_ROOT
}
if (-not $env:VCPKG_ROOT) {
    throw "vcpkg not found. Set VCPKG_ROOT or install vcpkg"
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
        "-DFPV_ENABLE_TESTS=OFF",
        "-DFPV_ENABLE_SDR=$(if ($WithSdr) { 'ON' } else { 'OFF' })"
    )
    if ($WithSdr) { $cmakeArgs += "-DVCPKG_MANIFEST_FEATURES=sdr" }

    Write-Host "`n--- Running CMake Configure ---"
    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) {
        Write-Host "CMake configure failed with code $LASTEXITCODE"
        return $false
    }

    Write-Host "`n--- Running CMake Build ---"
    & cmake --build $BuildDir --config $Configuration --parallel
    if ($LASTEXITCODE -ne 0) {
        Write-Host "CMake build failed with code $LASTEXITCODE"
        return $false
    }
    return $true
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
Get-ChildItem -Path $Exe.DirectoryName -Filter "*.dll" -ErrorAction SilentlyContinue |
    ForEach-Object { Copy-Item $_.FullName $Dist; Write-Host "bundled DLL: $($_.Name)" }

New-Item -ItemType Directory -Force -Path (Join-Path $Dist "docs") | Out-Null
Copy-Item (Join-Path $Root "README.md") $Dist -ErrorAction SilentlyContinue
Copy-Item (Join-Path $Root "LICENSE") $Dist -ErrorAction SilentlyContinue
Copy-Item (Join-Path $Root "docs/*") (Join-Path $Dist "docs") -ErrorAction SilentlyContinue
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
