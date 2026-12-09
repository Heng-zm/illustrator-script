<#
.SYNOPSIS
    Builds the offline QR decoder used by the "Import Old QR Image" feature.

.DESCRIPTION
    Default target is the native C++ helper (ZXing-C++ + stb_image). It is about
    2 MB and decodes a typical QR in ~20 ms, versus ~600 ms for the old
    PowerShell + zxing.dll path. It needs cmake, ninja, git and a MinGW-w64 g++
    on PATH (MSYS2 or winlibs). Font/no external DLLs: it is linked statically.

    -Target managed publishes the optional .NET fallback instead. That build is
    larger and slower, but only needs the .NET SDK. Pass -p:PublishAot=true to
    dotnet publish yourself on a machine with the MSVC linker for the best
    managed result.

    The finished OzoQrDecode.exe is copied to lib/ and, unless -SkipSync is
    passed, to the two generated script folders so tools/check-syntax.js passes.
#>
param(
    [ValidateSet("native", "managed")]
    [string]$Target = "native",
    [string]$CacheDir = "",
    [switch]$SkipSync
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
if (-not $Root) { $Root = (Get-Location).Path }
if (-not (Test-Path -LiteralPath (Join-Path $Root "lib"))) {
    throw "Could not find the repository root (expected $(Join-Path $Root 'lib'))."
}
$Lib = Join-Path $Root "lib"
$NativeDir = Join-Path $Root "tools\qr-decoder\native"
$ExeName = "OzoQrDecode.exe"
$ExeOut = Join-Path $Lib $ExeName

function Require-Command($Name) {
    $command = Get-Command $Name -ErrorAction SilentlyContinue
    if (-not $command) {
        throw "$Name was not found on PATH. Install it (see the script header) and try again."
    }
    return $command
}

function Sync-Decoder {
    $targets = @(
        (Join-Path $Root "Script all\lib"),
        (Join-Path $Root "plugin\com.ozo.illustrator.tools\scripts\lib")
    )
    foreach ($dir in $targets) {
        if (Test-Path -LiteralPath $dir) {
            Copy-Item -LiteralPath $ExeOut -Destination $dir -Force
            $rel = $dir.Substring($Root.Length).TrimStart('\')
            Write-Host "  synced $rel\$ExeName" -ForegroundColor Gray
        }
    }
}

New-Item -ItemType Directory -Force -Path $Lib | Out-Null

if ($Target -eq "native") {
    Require-Command git | Out-Null
    Require-Command cmake | Out-Null
    Require-Command ninja | Out-Null
    Require-Command g++ | Out-Null

    $cache = if ($CacheDir) { $CacheDir } else { Join-Path $Root "tools\qr-decoder\.build" }
    New-Item -ItemType Directory -Force -Path $cache | Out-Null
    $source = Join-Path $cache "zxing-cpp"

    if (-not (Test-Path -LiteralPath (Join-Path $source "CMakeLists.txt"))) {
        Write-Host "[*] Cloning ZXing-C++ v2.3.0..." -ForegroundColor Yellow
        & git clone --depth 1 --branch v2.3.0 https://github.com/zxing-cpp/zxing-cpp.git $source
        if ($LASTEXITCODE -ne 0) { throw "Could not clone ZXing-C++." }
    }

    $buildDir = Join-Path $cache "zxing-build"
    Write-Host "[*] Configuring ZXing-C++..." -ForegroundColor Yellow
    # COMPILER_KNOWS_Os=OFF disables upstream's -Os override. GCC 16's
    # size-optimized path emits basic_string move-ctor symbols its bundled
    # libstdc++ does not define, which breaks the static link.
    $configureArgs = @(
        "-S", $source, "-B", $buildDir, "-G", "Ninja",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DCOMPILER_KNOWS_Os=OFF",
        "-DBUILD_SHARED_LIBS=OFF",
        "-DZXING_WRITERS=OFF",
        "-DZXING_USE_BUNDLED_ZINT=OFF",
        "-DZXING_EXAMPLES=OFF",
        "-DZXING_BLACKBOX_TESTS=OFF",
        "-DZXING_UNIT_TESTS=OFF",
        "-DZXING_C_API=OFF"
    )
    & cmake @configureArgs
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

    Write-Host "[*] Building ZXing-C++..." -ForegroundColor Yellow
    & cmake --build $buildDir --target ZXing
    if ($LASTEXITCODE -ne 0) { throw "ZXing-C++ build failed." }

    $libZXing = Join-Path $buildDir "core\libZXing.a"
    if (-not (Test-Path -LiteralPath $libZXing)) {
        throw "ZXing static library was not produced at $libZXing"
    }

    Write-Host "[*] Linking $ExeName..." -ForegroundColor Yellow
    $linkArgs = @(
        "-O2", "-DNDEBUG", "-std=c++20", "-s", "-static", "-municode",
        "-I$(Join-Path $source 'core\src')",
        "-I$NativeDir",
        (Join-Path $NativeDir "main.cpp"),
        $libZXing,
        "-o", $ExeOut
    )
    & g++ @linkArgs
    if ($LASTEXITCODE -ne 0) { throw "Link failed." }
}
else {
    Require-Command dotnet | Out-Null
    $project = Join-Path $Root "tools\qr-decoder\OzoQrDecode.csproj"
    $publishDir = Join-Path $Root "tools\qr-decoder\publish"
    Write-Host "[*] Publishing the managed fallback decoder..." -ForegroundColor Yellow
    & dotnet publish $project -c Release -r win-x64 --self-contained true `
        -p:PublishAot=false -p:PublishTrimmed=true -p:PublishSingleFile=true `
        -p:EnableCompressionInSingleFile=false -o $publishDir
    if ($LASTEXITCODE -ne 0) { throw "dotnet publish failed." }
    Copy-Item -LiteralPath (Join-Path $publishDir $ExeName) -Destination $ExeOut -Force
    Write-Warning "The managed decoder is ~8x larger and slower than the native build; prefer -Target native."
}

if (-not $SkipSync) {
    Sync-Decoder
}

$info = Get-Item -LiteralPath $ExeOut
Write-Host ""
Write-Host "Built $ExeName ($([math]::Round($info.Length / 1MB, 2)) MB) -> $ExeOut" -ForegroundColor Green
