# V5.1 交接（给下一个 agent）

日期：2026-12-04。分支 `release/v5-1-our-little-home`，远端 HEAD `58a7061`。

## 现在能跑的东西

| 项 | 状态 |
|---|---|
| 宿主套件 | `LittleWorldAnniversary.exe --home-test ROOT OUT` = **78 checks / 0 failures**，产出 21 张原生 BMP 到 `OUT` |
| 离线固件 | `build/p4-v51-offline/little_world.bin`，V5 启动模式，**没有控制台 REPL**（`#if !CONFIG_LW_BOOT_MODE_V5` 包住 console_task），所以设备上 `status`/`shot` 无响应是设计如此 |
| Wi-Fi 固件 | `build/p4-v51-wifi/little_world.bin`，`0x494960` 4,802,912 B（分区余 24%）；C6 over SDIO 已通，`station ready` + DHCP + 扫描真实 AP |
| 待机屏 | 30 s 无操作进入，点任意处或「轻触屏幕 · 回到小世界」返回 |
| 中文输入法 | 待办编辑 → 自定义标题 → 全屏书写页（QWERTY + 拼音候选），词库字体在卡上 |
| 房间动效 | 双人持续慢放 + 1 px 呼吸 + 尘埃；夜间与白天同一姿态（不睡） |

## 只有交接时必须知道的三件事

1. **字体在卡上**：`dist/littleworld-v51-sd/littleworld/ime.ttf`（1,009,212 B，2,230 字子集）。设备从 `<resource_root>/ime.ttf` 用 `fopen` 读进 PSRAM 再 `lv_tiny_ttf_create_data()`；文件不在就回落内置子集（能打，候选少）。**把卡插到读卡器后要先把这个文件拷进卡上的 `littleworld/` 目录**，否则等于没生效。
2. **不要给整页做位移动画**。1024×600 容器每步要重画「旧位置 ∪ 新位置」，相册打开从 485 µs/帧涨到 3324 µs/帧。现做法：标题滑入、返回按钮滑入、标题下的 1 px 分隔线 `lw_v51_motion_grow()` 横向“画”出来。
3. **字体子集与词库必须同源**。`tools/charset_ime.txt` 是唯一来源：`tools/gen_ime_charset.py` 生成它（按音节轮转，400 音节 / 2,230 字），`tools/gen_pinyin_dict.py` 只保留其中字符并按 key 排序（短语必须一起排序，否则 LVGL 按首字母分桶时短语落在桶外），`tools/gen_fonts.ps1` 扫描源码时**排除 `lw_v51_pinyin_dict.c`**，否则 2,230 字会被当成界面文字烘进 22 px 字体（那是上一次体积爆炸的原因）。

## 常用命令

```powershell
# 宿主
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_demo.ps1
.\build\host-v51\LittleWorldAnniversary.exe --home-test 'dist\littleworld-v51-sd\littleworld' build\v45-assets\out

# 固件（脚本自己处理 staged 源与 Wi-Fi 补丁）
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_firmware.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_wifi_firmware.ps1

# 烧录（只写 app，不动 nvs/分区表/C6）
& 'D:\Espressif\LittleWorld\idf-tools\python_env\idf5.5_py3.12_env\Scripts\python.exe' -m esptool `
  --chip esp32p4 -p COM5 -b 460800 --before default_reset --after hard_reset --connect-attempts 3 `
  write_flash --flash_mode dio --flash_size 32MB --flash_freq 80m 0x10000 build\p4-v51-wifi\little_world.bin
```

改了 `host/lv_conf.h` 或 `firmware/sdkconfig*` 之后：删 `build\host-v51\lvgl_build\CMakeFiles\lvgl.dir`（宿主）/ `build\p4-v51-*\sdkconfig`（固件）再编，否则宏不会生效。

## 还没做完

- `reports/v51/TEST_REPORT.md` 缺失（`docs/V51_OUR_LITTLE_HOME.md:29` 已引用）。
- 15 类验收截图的第二轮视觉复核。
- 转场只做了页面标题/返回/分隔线；控制中心展开、Wi-Fi 页切换、礼物流程的节奏还没统一。
- Wi-Fi 真机全流程（连接加密热点 → 断线重连 → 忘记网络 → 重启自动重连）没跑完，SNTP 对时在 `pool.ntp.org` 无应答。
- 控制中心首次打开仍比第二次慢（约 256 ms vs 88 ms），烘焙面板的 25 张截图有 1 px 级像素差。
