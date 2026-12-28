param()

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$demoRoot = Split-Path -Parent $root
$raylib = Join-Path $demoRoot 'third_party\raylib'
$buildDir = Join-Path $root 'build'

if (-not (Test-Path (Join-Path $raylib 'include\raylib.h'))) {
    throw "Raylib not found at $raylib"
}

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$gpp = 'E:\VSCode\mingw64\bin\g++.exe'
if (-not (Test-Path $gpp)) {
    $cmd = Get-Command g++ -ErrorAction SilentlyContinue
    if (-not $cmd) { throw 'g++ not found. Check MinGW installation.' }
    $gpp = $cmd.Source
}

$sources = Get-ChildItem (Join-Path $root 'src') -Filter *.cpp |
    Sort-Object Name |
    ForEach-Object { $_.FullName }

$gccArgs = @(
    '-std=c++17',
    '-O2',
    '-Wall',
    '-Wextra',
    "-I$(Join-Path $root 'src')",
    "-I$(Join-Path $raylib 'include')"
) + $sources + @(
    '-o', (Join-Path $buildDir 'TankBattle.exe'),
    '-L' + (Join-Path $raylib 'lib'),
    '-lraylibdll',
    '-lwinhttp',
    '-lgdi32',
    '-lwinmm',
    '-lshell32',
    '-luser32'
)

& $gpp @gccArgs
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

Copy-Item (Join-Path $raylib 'lib\raylib.dll') $buildDir -Force

# Copy MinGW runtime DLLs so the exe also runs by double-click without PATH
$toolchainDir = 'E:\VSCode\mingw64\bin'
foreach ($dll in @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')) {
    $src = Join-Path $toolchainDir $dll
    if (Test-Path $src) {
        Copy-Item $src $buildDir -Force
    }
}

Write-Host "Build OK: $(Join-Path $buildDir 'TankBattle.exe')"