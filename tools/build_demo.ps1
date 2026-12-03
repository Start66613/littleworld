# Build (and optionally run) the Little World Windows demo.
#
# Usage:
#   pwsh -NoProfile -ExecutionPolicy Bypass -File tools/build_demo.ps1
#   pwsh -NoProfile -ExecutionPolicy Bypass -File tools/build_demo.ps1 -Run
#   pwsh -NoProfile -ExecutionPolicy Bypass -File tools/build_demo.ps1 -Reconfigure

[CmdletBinding()]
param(
    [switch]$Run,
    [switch]$Reconfigure,
    [switch]$Legacy,
    [string]$LvglDir,
    [string]$BuildDir = 'build/host-v51',
    [string]$ContentRoot
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$hostDir = Join-Path $root 'host'
if (-not [IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir = Join-Path $root $BuildDir
}
$legacyOption = if ($Legacy) {'ON'} else {'OFF'}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw "vswhere.exe not found: $vswhere" }
$install = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $install) { throw 'No Visual Studio installation with the C++ toolchain was found.' }
$vcvars = Join-Path $install 'VC/Auxiliary/Build/vcvars64.bat'
$setup = cmd /c "`"$vcvars`" >nul 2>&1 && set"
foreach ($line in $setup) {
    if ($line -match '^([^=]+)=(.*)$') {
        Set-Item -Path ("env:" + $Matches[1]) -Value $Matches[2]
    }
}

# cmake/ninja come from the ESP-IDF tools already installed on this machine.
. (Join-Path $PSScriptRoot 'activate_env.ps1') | Out-Null
if (-not $LvglDir) {
    $LvglDir = Join-Path $root 'firmware/managed_components/lvgl__lvgl'
    if (-not (Test-Path -LiteralPath (Join-Path $LvglDir 'lvgl.h'))) {
        $LvglDir = 'D:\Espressif\LittleWorld\sources\waveshare-7b\examples\esp-idf\09_lvgl_demo_v9\managed_components\lvgl__lvgl'
    }
}
if (-not (Test-Path -LiteralPath (Join-Path $LvglDir 'lvgl.h'))) { throw 'LVGL 9.5.0 sources missing; pass -LvglDir explicitly.' }

$cache = Join-Path $buildDir 'CMakeCache.txt'
if ($Reconfigure -or -not (Test-Path $cache) -or
    -not (Select-String -Quiet -LiteralPath $cache -SimpleMatch "LW_BUILD_LEGACY_HOST:BOOL=$legacyOption")) {
    Write-Host 'configuring...'
    & cmake -S $hostDir -B $buildDir -G Ninja -DCMAKE_BUILD_TYPE=Release "-DLVGL_DIR=$LvglDir" "-DLW_BUILD_LEGACY_HOST=$legacyOption" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed ($LASTEXITCODE)" }
}

Write-Host 'building...'
& ninja -j 6 -C $buildDir
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }

$exe = Join-Path $buildDir $(if ($Legacy) {'LittleWorld.exe'} else {'LittleWorldAnniversary.exe'})
Write-Output ''
Write-Output "demo: $exe"
Get-Item -LiteralPath $exe | Select-Object Name, Length, LastWriteTime | Format-List

if ($Run) {
    if ($ContentRoot -and -not $Legacy) { & $exe --window $ContentRoot } else { & $exe --window }
}
