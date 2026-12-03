# Little World V5.1 Wi-Fi 固件

目标为 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B rev3.x。使用 ESP-IDF 5.5.5、LVGL 9.5.0、ESP-Hosted 1.4.7 和 esp_wifi_remote 1.2.5。Wi-Fi 版通过 SDIO 使用板上的 ESP32-C6，同时编译 SNTP 校时。接通网络并取得 IP 后，校时任务才初始化 SNTP。

## Windows 编译

在仓库根目录运行以下命令。

```powershell
pwsh -File tools/build_firmware.ps1
pwsh -File tools/build_wifi_firmware.ps1
```

离线镜像位于 `build/p4-v51-offline/little_world.bin`。Wi-Fi 镜像位于 `build/p4-v51-wifi/little_world.bin`。两个脚本可用 `-BuildDir` 指定各自的构建目录。使用单独的目录可保留各自的依赖、配置与编译结果。

Wi-Fi 脚本在其构建目录内准备独立源码副本，使用 `firmware/dependencies.wifi.lock` 锁定依赖。在组件解析完成后，它将经历史板测验证的 DMA 分配补丁应用到该副本。接收缓冲区优先分配内部 DMA 内存，空间不足时使用支持 DMA 的 PSRAM。SDIO 双向队列均为 20 项。离线构建使用原清单和独立依赖锁。[历史补丁记录](../tools/patches/esp_hosted-psram-mempool.md)

以上命令只生成 ESP32-P4 主应用镜像及其编译产物。V5.1 的 Wi-Fi 连接、扫描、SNTP 和内存裕量需在真实设备上复验。

