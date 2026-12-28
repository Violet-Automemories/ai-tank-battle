param(
    [switch]$SelfTest,
    [int]$Mode = 1
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'build\TankBattle.exe'

if (-not (Test-Path $exe)) {
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Set-Location $root

if ($SelfTest) {
    & $exe '--selftest'
    exit $LASTEXITCODE
}

Start-Process -FilePath $exe -WorkingDirectory $root -ArgumentList @('--mode', "$Mode")
Write-Host "TankBattle started (mode $Mode). Logs are written to $root\logs"