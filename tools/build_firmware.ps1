# SPDX-License-Identifier: MIT
[CmdletBinding()]
param([string]$BuildDir = 'build/p4-v51-offline', [ValidateRange(1,32)][int]$Jobs = 6)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$firmware = Join-Path $root 'firmware'
if (-not [IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir = Join-Path $root $BuildDir
}
$BuildDir = [IO.Path]::GetFullPath($BuildDir)
if ($BuildDir -eq $firmware) { throw 'Choose a separate build directory.' }
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
if (-not $env:IDF_PATH) {
    . (Join-Path $PSScriptRoot 'activate_env.ps1') | Out-Null
}
$idf = Join-Path $env:IDF_PATH 'tools/idf.py'
if ((python $idf --version) -ne 'ESP-IDF v5.5.5') { throw 'Activate ESP-IDF v5.5.5.' }

$profile = @(
    'CONFIG_IDF_TARGET="esp32p4"',
    'CONFIG_ESP32P4_REV_MIN_300=y',
    'CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y',
    'CONFIG_LW_BOOT_MODE_V5=y',
    'CONFIG_LV_USE_FS_MEMFS=y'
)
$sdkconfig = Join-Path $BuildDir 'sdkconfig'
function Assert-Profile {
    $settings = Get-Content -LiteralPath $sdkconfig
    foreach ($setting in $profile) {
        if ($settings -cnotcontains $setting) { throw "Expected $setting. Use a fresh build directory." }
    }
    if ($settings -ccontains 'CONFIG_LW_NET_WIFI_ENABLE=y') { throw 'Use a fresh offline build directory.' }
}
if (Test-Path -LiteralPath $sdkconfig) { Assert-Profile }

$pinned = Join-Path $firmware 'dependencies.os.lock'
$lock = Join-Path $BuildDir 'dependencies.os.lock'
Copy-Item -LiteralPath $pinned -Destination $lock -Force
$idfArgs = @(
    '-C', $firmware, '-B', $BuildDir, "-DSDKCONFIG=$sdkconfig",
    '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.rev3_x;sdkconfig.os;sdkconfig.anniversary',
    "-DLW_DEPENDENCIES_LOCK=$lock", '-DLW_LEGACY_FIRMWARE=OFF', 'build'
)
$env:IDF_PY_BUILD_JOBS = [string]$Jobs
python $idf @idfArgs
if ($LASTEXITCODE -ne 0) { throw "ESP-IDF build failed ($LASTEXITCODE)." }
if ((Get-FileHash $pinned).Hash -ne (Get-FileHash $lock).Hash) {
    throw 'The resolved dependencies differ from firmware/dependencies.os.lock.'
}
Assert-Profile
$image = Get-Item -LiteralPath (Join-Path $BuildDir 'little_world.bin')
"{0} bytes {1}" -f $image.Length, $image.FullName
Get-FileHash -LiteralPath $image.FullName
