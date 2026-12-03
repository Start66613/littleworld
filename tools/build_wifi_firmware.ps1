# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [string]$BuildDir = 'build/p4-v51-wifi',
    [ValidateRange(1,32)][int]$Jobs = 6
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$firmware = Join-Path $root 'firmware'
if (-not [IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir = Join-Path $root $BuildDir
}
$BuildDir = [IO.Path]::GetFullPath($BuildDir)
$firmwarePrefix = $firmware + [IO.Path]::DirectorySeparatorChar
if ($BuildDir -eq $root -or $BuildDir -eq $firmware -or
    $BuildDir.StartsWith($firmwarePrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a separate build directory outside the firmware source.'
}
if (-not $env:IDF_PATH) {
    . (Join-Path $PSScriptRoot 'activate_env.ps1') | Out-Null
}
$idf = Join-Path $env:IDF_PATH 'tools/idf.py'
if ((python $idf --version) -ne 'ESP-IDF v5.5.5') { throw 'Activate ESP-IDF v5.5.5.' }

$snapshot = Join-Path $BuildDir 'source'
$staged = Join-Path $snapshot 'firmware'
$assetDirectory = Join-Path $snapshot 'assets/visual-v4-2/runtime'
New-Item -ItemType Directory -Force -Path $staged, $assetDirectory | Out-Null

function Copy-SourceTree([string]$Origin, [string]$Destination) {
    # Robocopy uses exit codes 0 through 7 for successful copies.
    $PSNativeCommandUseErrorActionPreference = $false
    & robocopy $Origin $Destination /E /XJ /XF idf_component.yml.offline /COPY:DAT /DCOPY:DA /R:1 /W:1 /NJH /NJS /NFL /NDL /NP
    if ($LASTEXITCODE -ge 8) { throw "Copy failed from $Origin ($LASTEXITCODE)." }
}

# The overlay and patched managed component live solely in the build snapshot.
# Keep source timestamps on unchanged files for incremental rebuilds.
foreach ($dir in @('components', 'main')) {
    Copy-SourceTree (Join-Path $firmware $dir) (Join-Path $staged $dir)
}
Copy-SourceTree (Join-Path $root 'rpg') (Join-Path $snapshot 'rpg')
Copy-Item -LiteralPath (Join-Path $root 'assets/visual-v4-2/runtime/daily-room-day.lwr') -Destination $assetDirectory -Force
foreach ($file in @(
    'CMakeLists.txt', 'partitions.csv', 'sdkconfig.defaults', 'sdkconfig.defaults.rev3_x',
    'sdkconfig.os', 'sdkconfig.anniversary', 'sdkconfig.v51.wifi'
)) {
    Copy-Item -LiteralPath (Join-Path $firmware $file) -Destination (Join-Path $staged $file) -Force
}
$manifest = Get-Content -Raw -LiteralPath (Join-Path $firmware 'main/idf_component.yml')
if ($manifest -match '(?m)^\s+espressif/esp_wifi_remote:') {
    throw 'Restore the original offline manifest before starting the isolated build.'
}
$overlay = Get-Content -Raw -LiteralPath (Join-Path $firmware 'idf_component_wifi.yml')
$stagedManifest = Join-Path $staged 'main/idf_component.yml'
[IO.File]::WriteAllText($stagedManifest, $manifest.TrimEnd() + [Environment]::NewLine + $overlay)

$settingsRequired = @(
    'CONFIG_IDF_TARGET="esp32p4"', 'CONFIG_ESP32P4_REV_MIN_300=y',
    'CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y', 'CONFIG_LW_BOOT_MODE_V5=y',
    'CONFIG_LV_USE_FS_MEMFS=y', 'CONFIG_LW_NET_WIFI_ENABLE=y', 'CONFIG_LW_NET_SNTP_ENABLE=y',
    'CONFIG_ESP_WIFI_REMOTE_LIBRARY_HOSTED=y', 'CONFIG_SLAVE_IDF_TARGET_ESP32C6=y',
    'CONFIG_ESP_HOSTED_SDIO_HOST_INTERFACE=y', 'CONFIG_ESP_HOSTED_USE_MEMPOOL=y',
    'CONFIG_ESP_HOSTED_SDIO_RX_Q_SIZE=20', 'CONFIG_ESP_HOSTED_SDIO_TX_Q_SIZE=20',
    'CONFIG_ESP_HOSTED_SDIO_OPTIMIZATION_RX_NONE=y', 'CONFIG_SPIRAM=y',
    'CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE=6144', 'CONFIG_ESP_MAIN_TASK_STACK_SIZE=10240'
)
$sdkconfig = Join-Path $BuildDir 'sdkconfig'
function Assert-WifiProfile {
    $settings = Get-Content -LiteralPath $sdkconfig
    foreach ($setting in $settingsRequired) {
        if ($settings -cnotcontains $setting) { throw "Expected $setting. Use a fresh Wi-Fi build directory." }
    }
}
if (Test-Path -LiteralPath $sdkconfig) { Assert-WifiProfile }

$pinned = Join-Path $firmware 'dependencies.wifi.lock'
$lock = Join-Path $BuildDir 'dependencies.wifi.lock'
Copy-Item -LiteralPath $pinned -Destination $lock -Force

$wrapper = Join-Path $staged 'managed_components/espressif__esp_hosted/host/port/include/os_wrapper.h'
$upstream = Join-Path $BuildDir 'hosted-os-wrapper.upstream.h'
$marker = '#define MEM_ALLOC(x)                     hosted_mem_alloc(x)'
if ((Test-Path -LiteralPath $wrapper) -and (Select-String -Quiet -SimpleMatch -LiteralPath $wrapper -Pattern $marker)) {
    if (-not (Test-Path -LiteralPath $upstream)) {
        throw 'Pinned upstream ESP-Hosted header is missing. Use a fresh build directory.'
    }
    Copy-Item -LiteralPath $upstream -Destination $wrapper -Force
}
$idfArgs = @(
    '-C', $staged, '-B', $BuildDir, "-DSDKCONFIG=$sdkconfig",
    '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.rev3_x;sdkconfig.os;sdkconfig.anniversary;sdkconfig.v51.wifi',
    "-DLW_DEPENDENCIES_LOCK=$lock", '-DLW_LEGACY_FIRMWARE=OFF', 'reconfigure'
)
python $idf @idfArgs
if ($LASTEXITCODE -ne 0) { throw "ESP-IDF Wi-Fi configure failed ($LASTEXITCODE)." }
if ((Get-FileHash $pinned).Hash -ne (Get-FileHash $lock).Hash) {
    throw 'The resolved dependencies differ from firmware/dependencies.wifi.lock.'
}
Assert-WifiProfile

$originalMacro = '(?m)^#define MEM_ALLOC\(x\)[ \t]+heap_caps_aligned_alloc\(64, \(x\), MALLOC_CAP_INTERNAL \| MALLOC_CAP_DMA \| MALLOC_CAP_8BIT\)(?=\r?$)'
$source = [IO.File]::ReadAllText($wrapper)
if ([regex]::Matches($source, $originalMacro).Count -ne 1) {
    throw 'Pinned ESP-Hosted DMA allocator has changed. Recheck the documented PSRAM patch.'
}
Copy-Item -LiteralPath $wrapper -Destination $upstream -Force
$replacement = @'
/* The ESP32-P4 SDMMC controller can DMA to supported external RAM. */
static inline void *hosted_mem_alloc(size_t size)
{
    void *memory = heap_caps_aligned_alloc(64, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    if (memory == NULL) {
        memory = heap_caps_aligned_alloc(64, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    }
    return memory;
}
#define MEM_ALLOC(x)                     hosted_mem_alloc(x)
'@
[IO.File]::WriteAllText($wrapper, [regex]::Replace($source, $originalMacro, $replacement))

cmake --build $BuildDir --parallel $Jobs
if ($LASTEXITCODE -ne 0) { throw "ESP-IDF Wi-Fi build failed ($LASTEXITCODE)." }
$image = Get-Item -LiteralPath (Join-Path $BuildDir 'little_world.bin')
"{0} bytes {1}" -f $image.Length, $image.FullName
Get-FileHash -LiteralPath $image.FullName

