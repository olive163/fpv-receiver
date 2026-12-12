<#
.SYNOPSIS
    Fails (exit code 1) when the portable distribution exceeds the 128 MB budget.
.DESCRIPTION
    The project deliberately caps the whole portable distribution - .exe, any
    bundled DLLs and resources - at 128 MB. This script is the enforcement
    point used both locally and in CI. It prints a per-file breakdown plus a
    budget table (exe / dll / resources) and checks both the unpacked folder
    and the zip archive.
.EXAMPLE
    ./scripts/measure_size.ps1 -Path dist/fpv-analog-receiver-win64 -ZipPath dist/fpv-analog-receiver-win64.zip
#>
param(
    [Parameter(Mandatory = $true)][string]$Path,
    [string]$ZipPath = "",
    [int]$LimitMB = 128
)

$ErrorActionPreference = "Stop"
if (-not (Test-Path $Path)) { throw "not found: $Path" }

$LimitBytes = $LimitMB * 1MB
$Files = Get-ChildItem -Path $Path -Recurse -File
$Total = ($Files | Measure-Object -Property Length -Sum).Sum

function Format-MB([double]$bytes) { "{0,8:N2} MB" -f ($bytes / 1MB) }

Write-Host "`n--- per-file breakdown (top 15) ---"
$Files | Sort-Object Length -Descending | Select-Object -First 15 | ForEach-Object {
    "{0}  {1}" -f (Format-MB $_.Length), $_.FullName.Substring($Path.Length).TrimStart("\", "/")
}

$ExeBytes = ($Files | Where-Object { $_.Extension -eq ".exe" } |
    Measure-Object -Property Length -Sum).Sum
$DllBytes = ($Files | Where-Object { $_.Extension -eq ".dll" } |
    Measure-Object -Property Length -Sum).Sum
if ($null -eq $ExeBytes) { $ExeBytes = 0 }
if ($null -eq $DllBytes) { $DllBytes = 0 }
$ResBytes = $Total - $ExeBytes - $DllBytes

Write-Host "`n--- budget (limit $LimitMB MB) ---"
Write-Host ("main exe:       {0}" -f (Format-MB $ExeBytes))
Write-Host ("dlls:           {0}" -f (Format-MB $DllBytes))
Write-Host ("docs/resources: {0}" -f (Format-MB $ResBytes))
Write-Host ("unpacked total: {0}" -f (Format-MB $Total))

$Failed = $false
if ($Total -gt $LimitBytes) {
    Write-Host "FAIL: unpacked distribution exceeds the $LimitMB MB limit" -ForegroundColor Red
    $Failed = $true
}

if ($ZipPath -and (Test-Path $ZipPath)) {
    $ZipSize = (Get-Item $ZipPath).Length
    Write-Host ("zip archive:    {0}" -f (Format-MB $ZipSize))
    if ($ZipSize -gt $LimitBytes) {
        Write-Host "FAIL: zip archive exceeds the $LimitMB MB limit" -ForegroundColor Red
        $Failed = $true
    }
}

if ($Failed) {
    Write-Host "`nSIZE CHECK FAILED" -ForegroundColor Red
    exit 1
}
Write-Host "`nSIZE CHECK PASSED: $([math]::Round($Total / 1MB, 2)) MB of $LimitMB MB used" -ForegroundColor Green
exit 0
