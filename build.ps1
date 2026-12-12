# build.ps1 - configure + build Release with MSVC.
# Usage: .\build.ps1 [-MemProc "C:\path\to\MemProcFS"]
param(
    [string]$MemProc = ""
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

# --- locate a CMake that knows the Visual Studio generator --------------
$cmake = $null
$vsCmake = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\2022\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -ErrorAction SilentlyContinue |
           Select-Object -First 1
if ($vsCmake) { $cmake = $vsCmake.FullName }
if (-not $cmake) {
    $sys = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($sys) { $cmake = $sys.Source }
}
if (-not $cmake) {
    throw "Khong tim thay CMake. Cai Visual Studio 2022 (workload 'Desktop development with C++') hoac cmake.org."
}
Write-Host "[build] cmake: $cmake"

# --- locate MSVC ------------------------------------------------------
$msvc = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe" -ErrorAction SilentlyContinue |
        Select-Object -First 1
if (-not $msvc) {
    throw "Khong tim thay MSVC. Mo Visual Studio Installer, them workload 'Desktop development with C++'."
}
Write-Host "[build] msvc : $($msvc.FullName)"

# --- MemProcFS --------------------------------------------------------
if (-not $MemProc) {
    $candidate = Join-Path $PSScriptRoot "vendor\memprocfs"
    if ((Test-Path (Join-Path $candidate "vmmdll.h")) -or
        (Test-Path (Join-Path $candidate "vmm\vmmdll.h"))) { $MemProc = $candidate }
}
if (-not $MemProc) {
    throw @"
Khong tim thay MemProcFS.
1. Tai: https://github.com/ufrisk/MemProcFS/releases  (file MemProcFS.zip)
2. Giai nen vao: $PSScriptRoot\vendor\memprocfs
3. Thu muc phai co: vmmdll.h, vmm.dll, leechcore.dll
Hoac chay lai: .\build.ps1 -MemProc "D:\MemProcFS"
"@
}
$hdrRoot = Join-Path $MemProc "vmmdll.h"
$hdrSub  = Join-Path $MemProc "vmm\vmmdll.h"
if (-not (Test-Path $hdrRoot) -and -not (Test-Path $hdrSub)) {
    throw "MemProcFS khong hop le: khong thay vmmdll.h trong $MemProc"
}
Write-Host "[build] memproc: $MemProc"

# --- configure + build ------------------------------------------------
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DMEMPROC_DIR="$MemProc"
if ($LASTEXITCODE -ne 0) { throw "CMake configure that bai." }

& $cmake --build build --config Release
if ($LASTEXITCODE -ne 0) { throw "Build that bai." }

$exe = Join-Path $PSScriptRoot "build\Release\val_dma.exe"
if (Test-Path $exe) {
    Write-Host ""
    Write-Host "[build] OK -> $exe" -ForegroundColor Green
} else {
    throw "Build xong nhung khong thay $exe"
}
