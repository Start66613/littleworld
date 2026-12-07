# Little World V5.1 · 我们的小家

送给她的两周年礼物：一台能长期长大的小世界。基于 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B（7 英寸 1024×600 触摸屏、rev3.x、32 MB Flash），使用 ESP-IDF 5.5.5 与 LVGL 9.5.0，支持 Windows/Linux 宿主模拟器。

![Little World V5.1 白天的房间](reports/v51/screenshots/01-day-room.png)

## 当前功能

- 首启欢迎语、精选照片、长信和回忆录。
- 像素双人客厅、昼夜场景、角色互动、相框与玻璃时钟。
- 庭院与宠物活动；使用对应 V5.1 SD 卡资源。
- 待办与提醒、中文拼音输入、快捷栏和控制中心。
- 离线使用；Wi-Fi 版支持联网及时间同步，实板状态以验收记录为准。
- 实验性天气后端：联网后通过公网 IP 估算城市，获取天气数据；尚未接入场景/UI，需完成 Wi-Fi 固件、实板联网和用户启用控制的验证。

## 快速开始

Windows 在仓库根目录运行 `Start-Anniversary.bat --sample`。使用本地 Studio 制作私人内容并导出到 SD 卡。

- [小家使用与构建](docs/V51_OUR_LITTLE_HOME.md)
- [Studio 导入指南](docs/V5_CONTENT_GUIDE.md)
- [V5.1 验收与 LVGL 截图](reports/v51/TEST_REPORT.md)
- [天气后端设计与限制](docs/V51_LIVE_WEATHER.md)

## 构建与测试

```powershell
# Windows 模拟器、离线固件、Wi-Fi 固件
pwsh -File tools/build_demo.ps1
pwsh -File tools/build_firmware.ps1
pwsh -File tools/build_wifi_firmware.ps1
```

```sh
# Linux 核心测试和原生 LVGL 模拟器
LW_SANITIZE=1 bash tools/run_host_tests.sh
bash tools/run_headless.sh
# 在 ESP-IDF 5.5.5 环境中构建离线固件
bash tools/build_firmware.sh
```

构建或宿主测试通过不代表实板验收通过。不要将私人照片、情书、存档、密钥或 Wi-Fi 密码提交到公开仓库。

## 目录

| 目录 | 用途 |
| --- | --- |
| firmware/ | ESP-IDF 固件、业务模型、LVGL UI、网络及资源组件 |
| host/ | Windows/Linux 宿主模拟器及交互回归 |
| studio/ | 本地纪念内容编辑器 |
| assets/ | 美术源资源与运行资源 |
| dist/ | 发行版示例 SD 卡资源 |
| tests/host/ | C 语言核心与后端测试 |
| tools/ | 构建、测试、资源转换工具 |
| docs/、reports/ | 设计、交接和验收记录 |

## 历史版本

旧版 UI、小游戏与 RPG 仍有独立构建和测试入口，不属于默认 V5.1 界面。

- [V5.0 Anniversary Edition](docs/V5_PRODUCT.md)
- [V4.25 微光手札](reports/v4-25/RELEASE.md)
- [V4 像素小屋](reports/visual-v4/README.md)
- [OS 2.0 系统设计](docs/design/SYSTEM_DESIGN.md)
- [历史 README 完整归档](docs/README_HISTORY.md)

## 许可

MIT（见 [LICENSE](LICENSE)）。Noto Sans SC 使用 SIL OFL 1.1，许可见 [OFL.txt](firmware/components/lw_ui/fonts/OFL.txt)。历史小游戏规则移植自 Little World Arcade（MIT）。
