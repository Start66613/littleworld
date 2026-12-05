# Little World V5.1 · 我们的小家

## Windows 体验

在项目根目录双击 `Start-Anniversary.bat`，或在终端运行 `./Start-Anniversary.bat --sample`。公开示例包含两张照片、回忆录和一封长信。首次进入后，模拟器保存进度。可从书架的回忆录再次播放开场。

- 点墙上相框查看照片，点相片可全屏。全屏下左右滑动翻页，单击显隐播放控制和说明。
- 点信封读信，点书架打开回忆录，点台灯切换灯光，点时钟调整时刻。
- 点沙发上的两个人会播放一个动作。动作播完后再点，会轮到动作包里下一个动作，夜间也可以点。
- 从底部上滑打开快捷栏，从右上边缘下拉打开控制中心。
- 勾选右下角待办可完成，点待办区域打开列表。待办可不设时间，定时提醒支持一次和每日重复。编辑时选择「自定义」可用拼音输入标题。

## 制作纪念版 SD 卡

在 Studio 配置首启欢迎语、精选照片顺序、照片日期和回忆、长信、回忆录与待办。导出 SD ZIP 后，把解压出的 `littleworld` 放到卡根目录。V5.1 导出同时附带拼音字体 `ime.ttf`，让自定义待办可以显示完整词库的候选字。已有 V5.0 的 `.lwpack` 和 SD 内容仍可打开。

要启用完整的公开房间和坐姿动作，把原发行包 `dist/littleworld-v4-sd/littleworld` 中的 `daily-room-day.lwr`、`daily-room.lwr`、`daily-room-night.lwr`、`daily.lwp` 一并复制到同一个目录。私人双人包使用相同契约，放在 SD 卡的同名位置。采用只读资源加载，首启进度和完成状态存放于设备设置。详细格式和来源见美术恢复清单。[美术恢复清单](V51_ART_INVENTORY.md)

## 固件构建

目标板为 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B，1024×600，rev3.x。使用 ESP-IDF 5.5.5 和 LVGL 9.5.0。

```powershell
pwsh -File tools/build_firmware.ps1
pwsh -File tools/build_wifi_firmware.ps1
```

Linux 离线构建执行 `bash tools/build_firmware.sh`。Wi-Fi 版沿用 C6 hosted over SDIO 及 SNTP。手动连接成功并取得 IP 后，设备会尝试把上次成功连接的网络保存在本机设置中。重启后设备会等无线模块就绪再回连，「忘记网络」会删除保存记录。Windows 模拟的网络只用于验证操作流程。

[Studio 内容制作](V5_CONTENT_GUIDE.md) · [V5.1 验收报告](../reports/v51/TEST_REPORT.md)
