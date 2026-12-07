<#
.SYNOPSIS
  Builds jobscraper with g++ (MSYS2 UCRT64 / MinGW-w64) without needing CMake.

.EXAMPLE
  .\build.ps1                 # release build -> build\jobscraper.exe
  .\build.ps1 -Test           # build and run unit tests
  .\build.ps1 -Clean -Debug   # clean debug build
  .\build.ps1 -MingwBin D:\msys64\ucrt64\bin
#>
param(
    [string]$MingwBin = "",
    [switch]$Debug,
    [switch]$Clean,
    [switch]$Test
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
Set-Location $root

if ($MingwBin) { $env:PATH = "$MingwBin;$env:PATH" }
$gxx = Get-Command g++ -ErrorAction SilentlyContinue
if (-not $gxx) {
    throw "g++ not found. Install MSYS2 (pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-openssl) and pass -MingwBin <msys64>\ucrt64\bin"
}
# The OpenSSL DLLs must be found at runtime too.
$env:PATH = "$(Split-Path $gxx.Source);$env:PATH"

$outDir = Join-Path $root "build"
$objDir = Join-Path $outDir ($(if ($Debug) { "obj-debug" } else { "obj" }))
if ($Clean -and (Test-Path $outDir)) { Remove-Item -Recurse -Force $outDir }
New-Item -ItemType Directory -Force $objDir | Out-Null

$flags = @(
    "-std=c++20", "-Wall", "-Wextra", "-Wa,-mbig-obj",
    "-Isrc", "-isystem", "third_party", "-isystem", "third_party/httplib",
    "-DCPPHTTPLIB_OPENSSL_SUPPORT", "-D_WIN32_WINNT=0x0A00", "-DNOMINMAX", "-DWIN32_LEAN_AND_MEAN"
)
$flags += $(if ($Debug) { @("-O0", "-g") } else { @("-O2") })
$libs = @("-lssl", "-lcrypto", "-lws2_32", "-lcrypt32")

# Recompile a source when it, or any project header, is newer than its object.
$newestHeader = (Get-ChildItem -Recurse src -Include *.h | Measure-Object LastWriteTime -Maximum).Maximum
$sources = @(Get-ChildItem -Recurse src, tests -Filter *.cpp)
$procs = @()
$objects = @{}
foreach ($src in $sources) {
    $rel = Resolve-Path -Relative $src.FullName
    $obj = Join-Path $objDir (($rel -replace '^[.\\/]+', '' -replace '[\\/]', '_') -replace '\.cpp$', '.o')
    $objects[$src.FullName] = $obj
    $stale = -not (Test-Path $obj) -or
             ($src.LastWriteTime -gt (Get-Item $obj).LastWriteTime) -or
             ($newestHeader -gt (Get-Item $obj).LastWriteTime)
    if ($stale) {
        Write-Host "compiling $rel"
        $cmdArgs = ($flags + @("-c", $src.FullName, "-o", $obj)) | ForEach-Object { '"' + $_ + '"' }
        $p = Start-Process -FilePath $gxx.Source -ArgumentList $cmdArgs -NoNewWindow -PassThru
        $null = $p.Handle  # caches the handle so ExitCode is available after exit (PS 5.1 quirk)
        $procs += $p
    }
}
$procs | Wait-Process
$failed = @($procs | Where-Object { $_.ExitCode -ne 0 })
if ($failed.Count -gt 0) { throw "compilation failed" }

$main = $objects[(Resolve-Path src\main.cpp).Path]
$testMain = $objects[(Resolve-Path tests\unit_tests.cpp).Path]
$core = @($objects.Values | Where-Object { $_ -ne $main -and $_ -ne $testMain })

Write-Host "linking build\jobscraper.exe"
& $gxx.Source -o (Join-Path $outDir "jobscraper.exe") $main @core @libs
if ($LASTEXITCODE -ne 0) { throw "link failed" }

Write-Host "linking build\jobscraper_tests.exe"
& $gxx.Source -o (Join-Path $outDir "jobscraper_tests.exe") $testMain @core @libs
if ($LASTEXITCODE -ne 0) { throw "link failed" }

if ($Test) {
    & (Join-Path $outDir "jobscraper_tests.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests failed" }
}
Write-Host "done."
