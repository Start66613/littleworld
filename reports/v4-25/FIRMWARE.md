# V4.25 固件交叉编译验收

2026-11-24，Codex Cloud Linux x86-64。基线为 `test/muse-gift@0ed00ec`，新版构建使用提交 `519d68b4a46a542d18c5eab25ab87880c972af09` 的固件源码。目标为 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B，ESP32-P4 rev3.x 最小修订 3.0，32 MB Flash。使用仓库的 6 MiB 应用分区及离线 OS 配置。

## 编译环境

- ESP-IDF v5.5.5 `b774170ff46c393eeb5e495ea37936038d3f4f4f`，使用该提交的递归子模块。RISC-V GCC 14.2.0，工具发行版 `esp-14.2.0_20260121`。
- CMake 3.31.6、Ninja 1.11.1、Python 3.12.14、IDF Component Manager 2.5.2。
- 直连 Espressif 官方组件注册表，固定 Waveshare BSP 3.0.1、LVGL 9.5.0。解析得到 esp_lvgl_adapter 0.6.4、esp_codec_dev 1.5.11，纳入本次 `firmware/dependencies.os.lock`。历史 Windows 构建没有提交组件锁，过去的 button、解码器、FreeType、libpng 与 zlib 版本与本次不同。本次前后对照采用同一份解析结果。
- 拼接 `sdkconfig.defaults;sdkconfig.defaults.rev3_x;sdkconfig.os`。生成配置确认 OS V2、32 MB Flash、SD 长文件名、音频、三缓冲局部刷新和 PSRAM XIP。实验 Wi-Fi 关闭。

[构建说明与 Windows 命令](../../docs/p4/CLOUD_BUILD.md) · [历史参照日志](../logs/v43-board/build-os.log)

## 实测

| 项目 | 0ed00ec 基线 | V4.25.0 | 差值 |
| --- | ---: | ---: | ---: |
| 应用镜像 | 5,249,056 B | 6,095,216 B | +846,160 B |
| 6 MiB 分区剩余 | 1,042,400 B | 196,240 B | −846,160 B |
| XIP 映射的外部内存节合计 | 5,134,524 B | 5,980,812 B | +846,288 B |
| 其中 `.rodata` | 4,205,388 B | 5,040,412 B | +835,024 B |
| 静态 DIRAM | 265,160 B | 265,048 B | −112 B |
| 其中 `.bss` | 151,584 B | 151,600 B | +16 B |

两次交叉编译均通过 IDF 分区大小检查，生成的 `sdkconfig`、分区表和组件锁逐字节相同。新版剩余 3.12% 应用分区，构建会提示空间接近上限。新版增加的常量主要来自内嵌的两幅 1× RGB565 像素画和新增的中文字形。`esptool image_info --version 2` 确认 ESP32-P4 v3.0–v3.99、DIO、80 MHz、32 MB 和应用版本 4.25.0，镜像校验和与验证哈希均有效。

| 镜像 | SHA-256 |
| --- | --- |
| 0ed00ec | `a0afe20a0792d7309f9dbbc2debf17819595d8420261c02b7f503872f46114e7` |
| V4.25.0 | `7f72617cccad23c680346a754000d8f3de033257f68800d66dbb2003f9c7c082` |

链接映射统计由 `idf.py size` 生成，描述静态编译结果。设备运行时的空闲堆、PSRAM 需求与帧时间仍需测量。

## 硬件路径

带 ESP32-C6 的后续 `wip/wifi-hosted` 分支包含按需启用 SDIO、事件注册和 DHCP 的实板进展。该分支的完整运行还依赖未提交的 esp_hosted 接收池补丁，该补丁需要在托管组件更新后重放。此轮采用离线 OS 和原有分区部署。Wi-Fi 联调留在历史分支继续验证。

交叉编译完成后，目标板仍需要验证开机和触摸方向、首次设时与断电恢复、SD 卡缺失回退、扬声器播放、新场景停留时的 PSRAM 与帧时间。此轮没有连接或写入设备。

[历史 Wi-Fi 联调结果](https://github.com/Start66613/littleworld/blob/wip/wifi-hosted/docs/WIFI_BACKEND.md) · [接收池补丁](https://github.com/Start66613/littleworld/blob/wip/wifi-hosted/tools/patches/esp_hosted-psram-mempool.md)

## 合并 Wi-Fi 之后：手札图改为行程编码（2026-11-26）

`wip/wifi-hosted` 与 V4.25 都从礼物基线 `0ed00ec` 分出，合并后第一次链接通过、但**分区检查失败**：
镜像 `0x614020`（6,374,432 B）超出 6 MiB 应用分区 82,976 B。Wi-Fi 栈（esp_hosted + esp_wifi_remote +
`lw_net` 适配器）合计约 280,704 B，而 V4.25 只留下 196,240 B。

这 792,000 B 里最大的一块就是两幅 600×330 手札图。它们是大面积平涂的像素画，行程编码后
**112,396 B**（day 55,168 + night 57,228）：

- 生成器仍按 300×165 绘画；旧资产靠「横向复制每个像素 + 整行复制两次」展开成 600×330，解码器
  仍然做同样的展开，因此交给 LVGL 的字节与旧数组逐字节相同（Python 往返核对两幅图 0 像素差，
  宿主仍正常渲染手札页）；
- 编码格式：`op 0 + 颜色` 表示一个像素，`op 1 + 颜色 + 计数` 表示一段横向行程；
- 首次打开该页时按相位解码到 PSRAM（内部 RAM 放不下 396 KiB；PSRAM 不是瓶颈），分配失败时
  页面继续用程序化回退背景。

| 镜像 | 合并前 | 合并后 | 6 MiB 剩余 |
| --- | ---: | ---: | ---: |
| `os`（无射频，V4.25 功能） | 6,095,216 B | **5,554,000 B** | 737,456 B（12%） |
| `os-wifi`（本分支） | 6,374,432 B（超限） | **5,694,256 B** | 597,200 B（9%） |

ESP-IDF 5.5.5、同一套 `sdkconfig.defaults;sdkconfig.defaults.rev3_x;sdkconfig.{os,extra.wifi}`。
宿主编译与三套测试全绿：`HOST TESTS PASSED`、`V4 RESOURCE TESTS OK`、`CORE REGRESSION PASSED`
（Duo 82 / RPG 336 / Storage 33），`--os-v2-test` 803 项检查 1 项既有失败。

