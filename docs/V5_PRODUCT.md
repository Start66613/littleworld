# Little World 5.0 Anniversary Edition

Little World 是一台 1024×600 的桌面纪念相框。开机直接显示照片、时间、日期、在一起的天数和下一条提醒。横竖照片使用同一组 SD 卡资源。相册、情书、提醒和设置均可从桌面打开。

## 界面

对照了日系暖调相框、时钟优先的极简布局、轻手账三种方向。采用暖调相框的左右分区，纸张视觉留给情书。全屏相框轻触查看控制，夜间桌面点击即可恢复。默认轮播 15 秒，可暂停、手动切换或在设置修改间隔。

首次有电时确认本地时间。真实时间和本次通电手动校准时间可触发提醒。重启后的手动时间记录供再次确认，设置好时间即可恢复提醒。纪念日可用 Studio 导入，也可在设备上设置。

## 构建与使用

- Windows 相框模拟器运行 `Start-Anniversary.bat`。加 `--sample` 打开公开测试内容，省略时可读取 `private/card/littleworld`。
- Windows 手动构建运行 `pwsh -File tools/build_demo.ps1 -Reconfigure`。如需手动指定 LVGL 9.5.0 路径，追加 `-LvglDir <path>`。模拟器可用 `--window <内容目录>`。
- Linux 原生离屏模拟器和回归测试运行 `bash tools/run_headless.sh`。C 核心测试运行 `LW_SANITIZE=1 bash tools/run_host_tests.sh`。
- ESP32-P4 离线固件用 `pwsh -File tools/build_firmware.ps1` 或 ESP-IDF 5.5.5 环境中的 `bash tools/build_firmware.sh`。沿用 rev3.x、32 MB Flash、6 MiB 应用分区和锁定的 7B 板级依赖。
- 模拟器原生帧缓冲证据可通过 `LittleWorldAnniversary --test dist/littleworld-v5-sd/littleworld <输出目录>` 重现。个人内容截图保存在 `private/`。
- 私人照片、情书和默认提醒使用 [Studio 与 SD 卡指南](V5_CONTENT_GUIDE.md) 导入。公开示例卡位于 [dist/littleworld-v5-sd](../dist/littleworld-v5-sd/)。

V5 默认应用仅构建相框、时钟、情书、提醒、必需字体和硬件适配。历史玩法由独立的旧版构建配置和测试维护。默认固件可离线使用。可选 C6 网络适配和 SNTP 服务仍来自历史实现，V5 设置页目前提供手动校时。

[验收报告](../reports/v5/TEST_REPORT.md) · [板测清单](../reports/v5/HARDWARE_TODO.md)
