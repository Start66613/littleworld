# Little World V5.2 · 天气设置
1. 使用 Wi-Fi 固件，在控制中心连接 Wi-Fi。进入「设置 → 天气」。
2. 点「自动天气」后，才会通过公网 IP 估算城市，再用 Open-Meteo 查询天气（约每 15 分钟刷新；不是 GPS，也不是实测传感器）。网络、校时及服务异常会在设置页显示。最近有效预报最多保留一小时，断网时标作上次数据，失效后恢复成中性的阴天画面。
3. 或选择晴、多云、阴、雨、雷雨，客厅与庭院会使用同一个固定天气、不进行天气联网。选择保存在机身 NVS，正常重启后仍生效。下雪、雾等未配专用图，自动模式仍显示真实天气名称，场景用中性阴天。
4. 「设置 → TF 卡 Wi-Fi 备份」可在专用卡上开启。密码备份是明文，且默认关闭；时间快照和断电恢复的限制详见[TF 卡设置](V52_TF_DEVICE_SETTINGS.md)。

## 资源与验证
完整天气背景和动效放在 TF 卡，不内置于固件。以下命令生成一份**公开示例卡**到一个新目录，不触碰已有的设备或 TF 卡：
```sh
python3 tools/package_v52_weather.py build/v52-weather-card
```
组包保留最近提交的四张庭院雨/雷雨撑伞底图。已有私人卡可备份后再从示例包单独复制 `weather/` 和所需 `sfx/`；不拿公开示例覆盖私人相册、内容包或 `device/`。

- 模拟器使用注入的天气快照，不访问网络。Linux：`bash tools/run_headless.sh`；完整场景：`build/host-linux/LittleWorldAnniversary --weather-test build/v52-weather-card/littleworld build/weather-check`。
- Wi-Fi 固件入口：`pwsh -File tools/build_wifi_firmware.ps1`（ESP-IDF 5.5.5、ESP32-P4）。实机需单独验证：连接及 SNTP、所在网络能否访问两个服务、切换手动后不发新请求、重启及拔卡、各画面切换和帧率。时间恢复不作为 TLS 凭据。
- [Open-Meteo](https://open-meteo.com/) 提供天气数据；自动定位由 [ipapi.co](https://ipapi.co/) 提供，可能返回运营商或 VPN 所在地。
