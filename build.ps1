# build.ps1 - configure + build Release with MSVC.
# Tu dong tai MemProcFS neu chua co. Chi can Visual Studio 2022 (C++ workload).
#
# Usage:
#   .\build.ps1
#   .\build.ps1 -MemProc "D:\MemProcFS"     # dung ban co san
#   .\build.ps1 -SkipDownload                # khong tai, bao loi neu thieu

param(
    [string]$MemProc = "",
    [switch]$SkipDownload
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

function Find-CMake {
    $vsCmake = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\2022\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -ErrorAction SilentlyContinue |
               Select-Object -First 1
    if ($vsCmake) { return $vsCmake.FullName }
    $sys = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($sys) { return $sys.Source }
    return $null
}

function Find-Msvc {
    $msvc = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe" -ErrorAction SilentlyContinue |
            Select-Object -First 1
    if ($msvc) { return $msvc.FullName }
    return $null
}

function Test-MemProc([string]$path) {
    if (-not $path -or -not (Test-Path $path)) { return $false }
    return (Test-Path (Join-Path $path "vmmdll.h")) -or
           (Test-Path (Join-Path $path "vmm\vmmdll.h"))
}

function Install-MemProcFS([string]$dest) {
    Write-Host "[build] MemProcFS chua co -> dang tai..."
    $headers = @{ "User-Agent" = "valorant-dma-build" }
    $rel = Invoke-RestMethod -Uri "https://api.github.com/repos/ufrisk/MemProcFS/releases/latest" -Headers $headers
    $asset = $rel.assets |
             Where-Object { $_.name -match "win_x64.*\.zip$" } |
             Select-Object -First 1
    if (-not $asset) {
        throw "Khong tim thay asset win_x64 trong release MemProcFS."
    }
    Write-Host "[build] $($asset.name)"

    $tmp = Join-Path $env:TEMP ("memprocfs-" + [guid]::NewGuid().ToString("N"))
    $zip = Join-Path $tmp "m.zip"
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null

    Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $zip -UseBasicParsing
    Expand-Archive -Path $zip -DestinationPath $tmp -Force

    # zip co the boc trong 1 thu muc, hoac giai nen truc tiep
    $src = $tmp
    $hdr = Get-ChildItem $tmp -Recurse -Filter "vmmdll.h" | Select-Object -First 1
    if (-not $hdr) { throw "File zip khong chua vmmdll.h." }
    if ($hdr.DirectoryName -ne $tmp) { $src = $hdr.DirectoryName }

    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    Get-ChildItem $src -File | Copy-Item -Destination $dest -Force
    if (Test-Path (Join-Path $src "plugins")) {
        Copy-Item (Join-Path $src "plugins") -Destination $dest -Recurse -Force
    }
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue

    if (-not (Test-MemProc $dest)) {
        throw "Giai nen MemProcFS that bai: thieu vmmdll.h trong $dest"
    }
    Write-Host "[build] MemProcFS -> $dest"
}

# --- 1. CMake ---------------------------------------------------------
$cmake = Find-CMake
if (-not $cmake) {
    throw @"
Khong tim thay CMake.
Cai Visual Studio 2022 (Community) voi workload 'Desktop development with C++'.
CMake va MSVC nam san trong do - khong can cai rieng.
"@
}
Write-Host "[build] cmake: $cmake"

# --- 2. MSVC ----------------------------------------------------------
$msvc = Find-Msvc
if (-not $msvc) {
    throw @"
Khong tim thay MSVC.
Mo Visual Studio Installer -> Sua -> tick 'Desktop development with C++' -> Cai.
"@
}
Write-Host "[build] msvc : $msvc"

# --- 3. MemProcFS -----------------------------------------------------
if ($MemProc -and -not (Test-MemProc $MemProc)) {
    throw "Duong dan MemProc khong hop le: $MemProc (thieu vmmdll.h)"
}

if (-not (Test-MemProc $MemProc)) {
    $candidate = Join-Path $PSScriptRoot "vendor\memprocfs"
    if (Test-MemProc $candidate) {
        $MemProc = $candidate
    }
}

if (-not (Test-MemProc $MemProc)) {
    if ($SkipDownload) {
        throw @"
Khong tim thay MemProcFS va da bat -SkipDownload.
Tai: https://github.com/ufrisk/MemProcFS/releases
Giai nen vao: $PSScriptRoot\vendor\memprocfs
"@
    }
    $dest = Join-Path $PSScriptRoot "vendor\memprocfs"
    Install-MemProcFS $dest
    $MemProc = $dest
}
Write-Host "[build] memproc: $MemProc"

# --- 4. Configure + build ---------------------------------------------
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DMEMPROC_DIR="$MemProc"
if ($LASTEXITCODE -ne 0) { throw "CMake configure that bai." }

& $cmake --build build --config Release
if ($LASTEXITCODE -ne 0) { throw "Build that bai." }

$exe = Join-Path $PSScriptRoot "build\Release\val_dma.exe"
if (-not (Test-Path $exe)) {
    throw "Build xong nhung khong thay $exe"
}

Write-Host ""
Write-Host "[build] OK -> $exe" -ForegroundColor Green
