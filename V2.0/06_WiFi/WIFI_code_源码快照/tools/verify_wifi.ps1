# Windows: node, MinGW-w64 gcc, optional CC path. No real device access.
[CmdletBinding()]
param([string]$CC = $env:CC)
$ErrorActionPreference='Stop'
if (!$CC) {$CC='gcc'}
$CC=(Get-Command $CC -CommandType Application).Source
$oldPath=$env:Path
$env:Path="$(Split-Path -Parent $CC);$oldPath"
Push-Location -LiteralPath (Split-Path $PSScriptRoot -Parent)
try {
    $peer='..\..\01_主控固件\IronLink-DAQ-code_V2\Services\Inc\wifi_frame.h'
    if (!(Test-Path -LiteralPath $peer)) { $peer='..\IronLink-DAQ-code_V2\Services\Inc\wifi_frame.h' }
    if ((Test-Path -LiteralPath $peer) -and ((Get-Content -Raw $peer).Replace("`r","").Trim() -cne (Get-Content -Raw main/wifi_frame.h).Replace("`r","").Trim())) {
        throw 'Mismatched STM32 and ESP32 wire formats.'
    }
    $policy=Join-Path $env:TEMP "ironlink-policy-$PID.exe"
    & $CC -std=c11 -Wall -Wextra -Werror tests/test_setup.c -o $policy
    if ($LASTEXITCODE) {throw 'WiFi policy compile failed'}
    & $policy
    if ($LASTEXITCODE) {throw 'WiFi policy tests failed'}
    $routes=Join-Path $env:TEMP "ironlink-routes-$PID.exe"
    & $CC -std=c11 -Wall -Wextra -Werror tests/test_routes.c -o $routes
    if ($LASTEXITCODE) {throw 'Route tests compile failed'}
    & $routes
    if ($LASTEXITCODE) {throw 'Route tests failed'}
    $network=Join-Path $env:TEMP "ironlink-network-$PID.exe"
    & $CC -std=c11 -Wall -Wextra -Werror tests/test_network.c -o $network
    if ($LASTEXITCODE) {throw 'Network simulation compile failed'}
    & $network
    if ($LASTEXITCODE) {throw 'Network simulation failed'}
    $slots=Join-Path $env:TEMP "ironlink-slots-$PID.exe"
    & $CC -std=c11 -Wall -Wextra -Werror tests/test_slots.c -o $slots
    if ($LASTEXITCODE) {throw 'WiFi slot test compile failed'}
    & $slots
    if ($LASTEXITCODE) {throw 'WiFi slot test failed'}
    $frame=Join-Path $env:TEMP "ironlink-frame-$PID.exe"
    $auth=Join-Path $env:TEMP "ironlink-session-$PID.exe"
    & $CC -std=c11 -Wall -Wextra -Werror tests/test_wifi_frame.c -o $frame
    if ($LASTEXITCODE) {throw 'Frame test compile failed'}
    & $frame
    if ($LASTEXITCODE) {throw 'Frame test failed'}
    & $CC -std=c11 -Wall -Wextra -Werror tests/test_wifi_session.c -o $auth -lbcrypt
    if ($LASTEXITCODE) {throw 'Session test compile failed'}
    node tests/test_wifi.js $auth
    if ($LASTEXITCODE) {throw 'Client test failed'}
    foreach ($file in Get-ChildItem -LiteralPath .\miniprogram -Recurse -Filter '*.json') {
        Get-Content -LiteralPath $file.FullName -Raw -Encoding utf8 | ConvertFrom-Json | Out-Null
    }
    Write-Host 'PASS mini program JSON'
} finally {
    Pop-Location
    $env:Path=$oldPath
}
