# 云端编译 ESP32-P4 固件

目标为 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B，使用 ESP32-P4 rev3.x、32 MB Flash、1024×600 触摸屏。离线 OS 构建包含卡资源、音频和原生桌面入口。它使用 ESP-IDF v5.5.5、Waveshare BSP 3.0.1、LVGL 9.5.0 和 esp_lvgl_adapter 0.6.4。

## Linux 与 Codex Cloud

准备 Git、Python 3 及其 venv 模块、CMake、Ninja 和系统 C 编译器。Debian 或 Ubuntu 对应的基础包为 `git python3 python3-venv cmake ninja-build build-essential`。如果已有工具，直接复用。首次安装工具链和下载组件需要联网。从仓库根目录运行以下命令，SDK 与下载缓存放在仓库的同级目录。

```bash
lw_tool_dir="$(cd .. && pwd -P)/littleworld-tools"
mkdir -p "$lw_tool_dir"
git clone --depth 1 --branch v5.5.5 \
  https://github.com/espressif/esp-idf.git "$lw_tool_dir/esp-idf"
test "$(git -C "$lw_tool_dir/esp-idf" rev-parse HEAD)" = b774170ff46c393eeb5e495ea37936038d3f4f4f
git -C "$lw_tool_dir/esp-idf" submodule update --init --recursive --depth 1
export IDF_TOOLS_PATH="$lw_tool_dir/idf-tools"
export XDG_CACHE_HOME="$lw_tool_dir/cache"
(cd "$lw_tool_dir/esp-idf" && ./install.sh esp32p4)
source "$lw_tool_dir/esp-idf/export.sh"
bash tools/build_firmware.sh
```

后续会话导出同样的 `IDF_TOOLS_PATH` 和 `XDG_CACHE_HOME`，运行 `export.sh` 与构建脚本即可。脚本默认把镜像、ELF、引导程序、分区表和 `flasher_args.json` 放在 `build/p4-os/`。可传入其他构建目录，也可设 `IDF_PY_BUILD_JOBS=2` 限制并行编译。比较配置时给每套配置独立构建目录，避免旧 `sdkconfig` 覆盖新默认值。脚本仅编译并输出镜像字节数和 SHA-256。

`firmware/dependencies.os.lock` 固定本次验收的离线组件和内容哈希。脚本让组件管理器读写构建目录中的副本，并在解析发生变化时报告差异。历史日志中的 button、解码器、FreeType、libpng、zlib 与今天解析的版本不同。本次比较使用同一份组件解析。Windows 常规构建和实验 Wi-Fi 构建沿用各自现有的入口与锁文件。

GitHub Actions 的 **ESP32-P4 offline firmware** 使用 Espressif 官方镜像，固定到 v5.5.5 的镜像摘要。构建结果记录在运行日志中，构建镜像保留在相应的构建环境中。

[ESP-IDF v5.5.5](https://github.com/espressif/esp-idf/tree/v5.5.5) · [Espressif 官方镜像](https://hub.docker.com/r/espressif/idf/tags?name=v5.5.5) · [组件注册表](https://components.espressif.com/)

## Windows

在 ESP-IDF 5.5.5 PowerShell 中，从仓库根目录运行以下命令。构建使用与云端相同的组件锁和板卡配置。

```powershell
$build = Join-Path (Get-Location) 'build/p4-os'
New-Item -ItemType Directory -Force $build | Out-Null
Copy-Item firmware/dependencies.os.lock "$build/dependencies.os.lock"
idf.py -C firmware -B $build "-DSDKCONFIG=$build/sdkconfig" `
    '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.rev3_x;sdkconfig.os' `
    "-DLW_DEPENDENCIES_LOCK=$build/dependencies.os.lock" build
```

既有 D 盘工具链可继续用 `tools\build_v4_matrix.ps1 -Configs os -Fresh`。Windows 模拟器入口见仓库 README。实验 Wi-Fi 构建和实板进度见历史分支的说明。实际设备上的开机、触摸、PSRAM、SD 卡、音频和断电恢复需要用目标板验证。

[Wi-Fi bring-up](https://github.com/Start66613/littleworld/blob/wip/wifi-hosted/docs/WIFI_BACKEND.md) · [已记录的接收池补丁](https://github.com/Start66613/littleworld/blob/wip/wifi-hosted/tools/patches/esp_hosted-psram-mempool.md)
