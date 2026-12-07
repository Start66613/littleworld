# V5.2 整合与真机测试（2026-12-07 21:30）

接手 `origin/feature/v52-living-weather` = `9aeca0d`，本地建 `integration/v52-weather`。
`release/v5-1-our-little-home`（`201a98a`）是它的祖先，所以整合是**直进**，没有冲突、没有我改的代码。

## 1. 构建与测试

| 项 | 结果 |
|---|---|
| 宿主构建 | exit 0 |
| `--home-test` | **127 checks / 0 failures**（V5.1 是 101，新增 26 条来自环境/天气模型） |
| backend | `System 22 / net 216 / Wi-Fi bridge 153 / stress 2035 / diag 132 / recovery 150 / faults 157 / content 178`，**全 0 失败** |
| 离线固件 | `build/p4-v52-court/little_world.bin` = 4,528,496 B（28% 余量） |
| Wi-Fi 固件 | `build/p4-v51-wifi/little_world.bin` = **5,139,312 B**（`0x4e6b70`，18% 余量；V5.1 是 4,805,000 B 左右） |

## 2. 真机读数（COM5，115200，被动读日志）

Wi-Fi 镜像（出厂配置）：

```
boot: Little World ready, free heap 23310151 B
wifi: rejoining the remembered network
lw_display: 10s rendered=388 full=2 pixels/frame=15508 avg=2299 us max=36348 us over25ms=2   ← 开机首屏
lw_display: 10s rendered=399 full=0 pixels/frame=12922 avg=2045 us max=6977  us over25ms=0   ← 稳态 40 fps
```

小院（V5 模式没有控制台，为了不靠手点，我做了一个**只在测试构建里打开**的定时器：开机 12 s 调
`lw_v51_courtyard_open(lv_screen_active(), lw_v5_resource_root(), false, NULL)`，测完已
`git checkout -- firmware/main/app_main.c` 还原，未提交）：

```
court: autotest: root=/sdcard/littleworld available=1
court: autotest: open requested, ready=1
lw_display: 10s rendered=582 full=0 pixels/frame=19488 avg=11101 us max=15654 us over25ms=0
lw_display: 10s rendered=586 full=0 pixels/frame=17760 avg=11181 us max=15656 us over25ms=0
lw_display: 10s rendered=567 full=0 pixels/frame=21105 avg=10654 us max=15607 us over25ms=0
```

⇒ **小院 56–58 fps、平均 10.7–11.2 ms、p95 15.6 ms、没有一帧超过 25 ms**。卡上是
`courtyard.lwfa` 8,236,932 B 那一版（28 条记录），首次进场在这批日志里没有超过 100 ms 的帧。

## 3. 这批更新实际交付了什么、还差什么

`06cdefa feat(v5.2): ship the umbrella rain courtyard with new blink and breathing clips` 的内容是
**素材 + 模型**，不是接到界面上的功能：

- 新素材在 `assets-src/courtyard-rain-2026-12-07/runtime/`：`courtyard-rain-day.lwr`、
  `courtyard-rain-night.lwr`、`rain.lwfa`（1,359,184 B），**没有复制进 `dist/littleworld-v51-sd/littleworld/`**，
  所以现在的镜像和卡上的素材都用不到它们。
- 新组件 `firmware/components/lw_weather/`（`lw_weather.c` + `lw_weather_model.c`，含 HTTPS 天气与
  近似 IP 定位）和 `firmware/components/lw_environment/` 已经编进镜像（`main/CMakeLists.txt` 里
  `REQUIRES lw_weather lw_environment`），但**全仓没有任何 UI 代码 include 它们**：
  `grep -r 'lw_weather\|lw_environment' firmware/components/*/src` 只命中它们自己。
  ⇒ 天气/环境目前是死代码，界面还不会根据天气换庭院。

## 4. 建议的下一步（等对方或由我做，需要用户定）

1. 把三份雨天素材复制进 `dist/` 并写卡，再在 `lw_v5.c` 的庭院入口按 `lw_environment` 的天气挑选背景。
2. 界面上显示天气（庭院角标或控制中心磁贴），并接 `lw_weather_get()` 的 `status/kind/temperature`。
3. 雨天状态下关掉双人头部 clip 与呼吸 clip（manifest 里写明背景已经把两人画进去了，否则会叠两个头）。

## 5. 复现命令

```powershell
# 宿主
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_demo.ps1
build\host-v51\LittleWorldAnniversary.exe --home-test 'dist\littleworld-v51-sd\littleworld' build\v45-assets\v52-a

# Wi-Fi 固件（会自动叠加 idf_component_wifi.yml、校验 lock、打 PSRAM 补丁）
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_wifi_firmware.ps1

# 烧录（只写 app，不动 nvs/分区）
& '<idf-python>' -m esptool --chip esp32p4 -p COM5 -b 460800 --before default_reset --after hard_reset `
  write_flash --flash_mode dio --flash_size 32MB --flash_freq 80m 0x10000 build\p4-v51-wifi\little_world.bin
```
