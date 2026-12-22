# Builds the Sniffy WebAssembly target and serves it on http://127.0.0.1:8090/sniffy.html
#
# One-time setup (see WEB_BUILD.md):
#   - emsdk 5.0.5 installed + activated    (Qt 6.12 requires exactly this Emscripten)
#   - Qt 6.12.1 "wasm_singlethread" kit with the qtcharts module
#   - a desktop Qt 6.12.1 kit as QT_HOST_PATH
param(
    [string]$Emsdk = 'C:\wasm-dev\emsdk',
    [string]$QtWasm = 'C:\wasm-dev\Qt\6.12.1\wasm_singlethread',
    [string]$QtHost = 'C:/Qt/6.12.1/mingw_64',
    [string]$BuildDir = 'C:\wasm-dev\build-sniffy',
    [switch]$BusTest,
    [switch]$Serve,
    [switch]$Package
)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path (Join-Path $PSScriptRoot '..\..\sniffy')).Path
$env:EMSDK_QUIET = '1'
& "$Emsdk\emsdk_env.ps1" | Out-Null
$ninja = Get-Command ninja -ErrorAction SilentlyContinue
if (-not $ninja) { $env:PATH = 'C:\Qt\Tools\Ninja;' + $env:PATH }
$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmake) { $env:PATH = 'C:\Qt\Tools\CMake_64\bin;' + $env:PATH }

# qt-cmake is a .bat: go through cmd so "-DNAME=value" arguments are not split at "=".
cmd /c "`"$QtWasm\bin\qt-cmake.bat`" -G Ninja -S `"$source`" -B `"$BuildDir`" -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=$QtHost -DSNIFFY_USE_PCH=OFF -DSNIFFY_BUILD_BUS_TESTS=$($BusTest.IsPresent)"
if ($LASTEXITCODE -ne 0) { throw 'Wasm configure failed' }
cmake --build $BuildDir --parallel
if ($LASTEXITCODE -ne 0) { throw 'Wasm build failed' }
Write-Host "Built: $BuildDir\sniffy.html"

if ($Package) {
    # Everything that goes into <wordpress root>/app/ on the web host (see WEB_BUILD.md).
    $out = Join-Path $BuildDir 'package\app'
    Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory $out -Force | Out-Null
    foreach ($f in 'sniffy.js', 'sniffy.wasm', 'qtloader.js', 'sniffy-logo.png') { Copy-Item (Join-Path $BuildDir $f) $out }
    # New script URLs per package: Cloudflare caches .js for hours (same as web-build.yml).
    $v = Get-Date -Format 'yyyyMMddHHmmss'
    $shell = Get-Content (Join-Path $BuildDir 'sniffy.html') -Raw
    foreach ($f in 'sniffy.js', 'qtloader.js') {
        if (-not $shell.Contains("src=`"$f`"")) { throw "sniffy.html has no <script src=`"$f`">" }
        $shell = $shell.Replace("src=`"$f`"", "src=`"$f`?v=$v`"")
    }
    [IO.File]::WriteAllText((Join-Path $out 'app-shell.html'), $shell)
    $template = Join-Path $PSScriptRoot '..\..\..\LEO_cube\Web\webapp'
    Copy-Item (Join-Path $template 'index.php') $out
    Copy-Item (Join-Path $template '.htaccess') $out
    Write-Host "Package ready: $out"
}

if ($Serve) {
    python (Join-Path $PSScriptRoot 'dev_server.py') $BuildDir 8090
}
