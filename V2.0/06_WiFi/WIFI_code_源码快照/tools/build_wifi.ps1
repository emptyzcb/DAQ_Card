# From an ESP-IDF 5.5 PowerShell, run .\tools\build_wifi.ps1
# With -Port COMx the freshly built WiFi gateway will also be programmed.
[CmdletBinding()]
param(
    [string]$Port,
    [string]$BuildDir = (Join-Path $env:LOCALAPPDATA 'IronLink-DAQ\build_wifi_c3')
)
$ErrorActionPreference='Stop'
$Root = Split-Path $PSScriptRoot -Parent
if (!$env:IDF_PATH) {throw 'Run this script from an ESP-IDF PowerShell (v5.5).'}
$Idf = Join-Path $env:IDF_PATH 'tools\idf.py'
if (!(Test-Path -LiteralPath $Idf)) {throw 'IDF_PATH is invalid.'}
if ($Port -and $Port -notmatch '^COM[0-9]+$') {throw 'Use -Port COMx with the ESP32-C3 port number.'}
if ($BuildDir -match '[^\x00-\x7f]') {throw 'Use -BuildDir with an ASCII-only path, for example D:\IronLinkBuild\C3'}
$env:IDF_TARGET='esp32c3'
$env:PYTHONUTF8='1'
$env:CCACHE_DISABLE='1'
$env:IDF_CCACHE_ENABLE='0'
Push-Location -LiteralPath $Root
try {
    if (!(Test-Path -LiteralPath 'main\wifi_config.local.h')) {Write-Host 'No default router. Use the IronLink access point for initial setup.'}
    if (!(Test-Path -LiteralPath 'main\control.local.h')) {
        $rng=[System.Security.Cryptography.RandomNumberGenerator]::Create()
        $bytes=New-Object byte[] 16
        try {$rng.GetBytes($bytes)} finally {$rng.Dispose()}
        $key=[BitConverter]::ToString($bytes).Replace('-','').ToLowerInvariant()
        $line='#define IRONLINK_KEY "'+$key+'"'
        [IO.File]::WriteAllText((Join-Path $Root 'main\control.local.h'),$line+[Environment]::NewLine,[Text.Encoding]::ASCII)
        Write-Host 'Created a private control key in main/control.local.h'
    }
    if (!([IO.File]::ReadAllText((Join-Path $Root 'main\control.local.h')) -cmatch '(?m)^\s*#define\s+IRONLINK_KEY\s+"[0-9a-f]{32}"')) {
        throw 'Check the private control key. Expected 32 lower-case hexadecimal characters.'
    }
    & python $Idf -B $BuildDir -D IRONLINK_LEGACY_VOICE=OFF build
    if ($LASTEXITCODE -ne 0) {throw 'ESP-IDF build failed.'}
    $Dist=Join-Path $Root 'dist_ironlink'
    foreach ($name in @('bootloader\bootloader.bin','partition_table\partition-table.bin','ironlink_wifi.bin','flash_args')) {
        $to=Join-Path $Dist $name
        [IO.Directory]::CreateDirectory((Split-Path $to -Parent)) | Out-Null
        Copy-Item -LiteralPath (Join-Path $BuildDir $name) -Destination $to -Force
    }
    Write-Host "Local WiFi firmware (private): $Dist"
    if ($Port) {
        & python $Idf -B $BuildDir -p $Port flash
        if ($LASTEXITCODE -ne 0) {throw 'ESP32-C3 flash failed.'}
    }
} finally {Pop-Location}
