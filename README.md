<div align="center">

# Little World · 我们的小家

**把两个人的日常、回忆和一个会慢慢长大的世界，装进一块七英寸屏幕。**

Little World 是一个为两周年纪念日而制作的嵌入式互动小世界。  
它不是普通电子相框，也不只是桌面宠物，而是一个可以触摸、陪伴、收藏回忆并持续扩展的数字小家。

[![Linux host](https://github.com/Start66613/littleworld/actions/workflows/linux-host.yml/badge.svg?branch=main)](https://github.com/Start66613/littleworld/actions/workflows/linux-host.yml)
[![ESP32-P4](https://img.shields.io/badge/ESP32--P4-rev3.x-334155)](https://github.com/Start66613/littleworld)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5.5-334155)](https://github.com/espressif/esp-idf)
[![LVGL](https://img.shields.io/badge/LVGL-9.5.0-334155)](https://github.com/lvgl/lvgl)
[![License](https://img.shields.io/badge/license-MIT-334155)](LICENSE)

[开始体验](#快速开始) · [功能介绍](#功能介绍) · [技术架构](#技术架构) · [开发路线](#开发路线)

<img src="reports/v51/screenshots/01-day-room.png" alt="Little World V5.1 原生 LVGL 客厅截图" width="100%">

<sub>V5.1 公开示例 · 原生 LVGL 模拟器帧缓冲截图，非概念图。</sub>

</div>

## 一个属于两个人的小世界

小家以一封信和一段回忆开始。打开相框，可以翻看一起走过的时光；点点沙发上的两个人，会得到不同的回应；从窗边走出客厅，则来到有花草、长椅、宠物和偶尔飞过的龙的庭院。

项目采用 C 与原生 LVGL 在 ESP32-P4 上运行，不依赖浏览器来绘制设备主界面。私人照片、信件和纪念内容可以通过本地 Studio 自定义，也能在没有网络时继续使用。

**当前分支：V5.2 天气接入。** 设置可在自动联网与手动固定天气之间切换，客厅和庭院共用同一状态。固件和上板验证单列，不代表已经刷到设备。

## 场景画廊

### 白天与夜晚的庭院

<table>
<tr>
<td width="50%"><img src="docs/gallery/courtyard-day.png" alt="白天庭院美术资源" width="100%"></td>
<td width="50%"><img src="docs/gallery/courtyard-night.png" alt="夜晚庭院美术资源" width="100%"></td>
</tr>
<tr><td align="center">阳光下的小院</td><td align="center">夜色中的小院</td></tr>
</table>

以上庭院图片从当前公开 SD 卡的 1024×600 RGB565 场景文件直接解码而来，是实际运行资源的静态预览，不包含运行时宠物、UI 和动态效果。并非生成的概念图或实机照片。来源与转换说明见 [画廊说明](docs/gallery/README.md)。

### 角色动画与像素美术

<table>
<tr>
<td width="50%" align="center"><img src="assets/visual-v4-2/characters/couple.wave/preview.webp" width="240" alt="双人挥手动作资源预览"></td>
<td width="50%" align="center"><img src="assets/visual-v4-2/characters/dog.idle/preview.webp" width="140" alt="小狗待机动作资源预览"></td>
</tr>
<tr><td align="center">双人挥手 · 既有动作美术</td><td align="center">小狗待机 · 历史动作美术</td></tr>
</table>

角色预览来自仓库已有公开素材，展示美术风格及动画资源工作流，不代表新版庭院的全部动作。更多资源契约见 [V5.1 美术清单](docs/V51_ART_INVENTORY.md)。

### 纪念内容界面

<table>
<tr>
<td width="50%"><img src="reports/v5/screenshots/03-album.png" width="100%" alt="V5.0 相册运行截图"></td>
<td width="50%"><img src="reports/v5/screenshots/04-letter.png" width="100%" alt="V5.0 长信运行截图"></td>
</tr>
<tr><td align="center">相册 · V5.0 原生运行截图</td><td align="center">长信 · V5.0 原生运行截图</td></tr>
</table>

这两张为历史 Anniversary Edition 的公开示例截图，用于展示纪念功能的设计演进，并非 V5.1 最新布局。更多 V5.0 截图见 [历史验收报告](reports/v5/TEST_REPORT.md)。

## 功能介绍

| 模块 | 当前能力 | 状态 |
| --- | --- | --- |
| 纪念礼物 | 首次欢迎、精选照片、长信、回忆录，可重新播放 | 已接入 |
| 客厅 | 昼夜场景、沙发双人、呼吸和点按动作、玻璃时钟、照片相框 | 已接入 |
| 庭院 | 昼夜背景、小猫、小狗、史莱姆的活动路线与交互、飞龙 | 已接入 |
| 相册 | 照片查看、全屏、滑动切换、说明与轮播 | 已接入 |
| 待办与提醒 | 一次性/每日提醒、完成状态、中文拼音输入 | 已接入 |
| 控制中心 | 快捷栏、亮度、音量、屏幕控制、Wi-Fi 设置 | 已接入，硬件能力因构建配置而异 |
| 时间服务 | 离线手动设置、联网时间同步、昼夜判断 | 已接入，SNTP 实网需复测 |
| 本地 Studio | 编辑礼物、照片、文字、回忆与待办，导出 SD 卡包 | 已接入 |
| 天气设置 | 自动天气、固定晴／多云／阴／雨／雷雨，重启保留选项 | [开关与完整资源包](docs/V52_WEATHER_INTEGRATION.md) |
| 动态天气 | 客厅与庭院共用天气状态，背景与特效从 TF 卡加载 | V5.2 Wi-Fi 实机待验收 |
| TF 设备备份 | 可选 Wi-Fi 密码备份，时间快照恢复为待校时 | [使用说明](docs/V52_TF_DEVICE_SETTINGS.md) |
| 生态行为 | 蝴蝶、蜻蜓、萤火虫、蜗牛及宠物避雨规则 | 独立模型分支已通过 CI，未接入 main 场景 |

### 客厅与庭院交互

- 点墙上的相框查看照片；点信封读信；点书架打开回忆录。
- 点沙发上的双人播放动作，随资源包包含的动作逐步轮换。
- 点时钟进入时间设置，点台灯切换灯光，左下角「去庭院」进入庭院（需对应资源）。
- 庭院宠物沿预设路线活动，点击可触发反应；灯光与返回入口提供场景交互。
- 从屏幕底部上滑打开快捷栏，从右上边缘下拉进入控制中心。

### 本地纪念内容编辑器

Little World Studio 是单独的本地网页工具，用来管理设备内容，而不是设备主 UI。

支持首启欢迎语、照片顺序、照片日期与说明、长信、回忆录、待办、照片轮播和声音设置；支持 V5.0 内容包兼容和本地项目备份。完成后导出 SD ZIP，将其中的 `littleworld` 目录放到卡根目录。

[Studio 使用说明](studio/README.md) · [内容制作与导出](docs/V5_CONTENT_GUIDE.md)

## 技术架构

```mermaid
flowchart TD
    Studio["本地 Studio / SD 资源"] --> Content["lw_content / lw_storage"]
    WeatherAPI["IP 定位 + Open-Meteo"] --> Weather["lw_weather"]
    WiFi["ESP32-C6 / Wi-Fi / SNTP"] --> Net["lw_net"]
    Net --> Weather
    Net --> System["lw_system / 时间与硬件服务"]
    Content --> UI["lw_ui / 原生 LVGL"]
    System --> UI
    UI --> Room["客厅 / 相册 / 长信 / 待办"]
    UI --> Yard["庭院 / 宠物 / 动画"]
    Weather --> Env["天气与生态环境"]
    Env --> Room
    Env --> Yard
    UI --> Board["ESP32-P4 · 1024×600"]
    UI --> Host["Windows / Linux 模拟器"]
```

| 层级 | 技术 / 设计 |
| --- | --- |
| 目标设备 | Waveshare ESP32-P4-WIFI6-Touch-LCD-7B，rev3.x |
| 显示 | 7 英寸，1024×600，触摸交互 |
| 固件 | C、ESP-IDF 5.5.5、FreeRTOS |
| UI | LVGL 9.5.0，原生组件、像素图层、局部刷新 |
| 联网 | ESP32-C6 hosted / SDIO，Wi-Fi，SNTP |
| 存储 | 32 MB Flash，当前 6 MiB app / 4 MiB storage 分区；SD 卡存放大资源与内容 |
| 美术 | Meowa 辅助生产、RGB565/RGB565A8、LWSR/LWPX/LWFA 资源 |
| 测试 | C 核心单元测试、原生 LVGL 回归、Linux ASan/UBSan、ESP-IDF 构建 |

### 面向嵌入式的美术与性能

完整 1024×600 RGB565 背景约 1.23 MB，因此运行时不应把所有场景的全部动画帧都作为整屏视频加载。项目采用静态底图、独立精灵与局部图层、异步 SD 读取和资源缓存，尽量减少重复解码、无效刷新和 LVGL 线程等待。

历史 V5.1 验收中（`3ba986c` 基线，Windows 模拟器）：

| 场景 | 刷新像素减少 |
| --- | ---: |
| 客厅待机 5 秒 | 74.4% |
| 双人挥手 | 70.0% |
| 快捷栏 | 61.6% |
| 控制中心 | 73.5% |

这些数字是模拟器刷新负担，不是整机性能倍数。12 月 7 日庭院上传提交记录的匹配卡实板客厅为约 40 FPS、平均渲染约 2.05 ms；庭院自身的最新实板性能仍未测量。来源：[V5.1 验收报告](reports/v51/TEST_REPORT.md) · [庭院更新提交](https://github.com/Start66613/littleworld/commit/4b03d6a19aa2835e0e83827773b058017f5cb513)。

## 快速开始

### Windows 模拟器

```powershell
git clone https://github.com/Start66613/littleworld.git
cd littleworld
.\Start-Anniversary.bat --sample
```

首次构建需 PowerShell 7、Visual Studio C++ 工具链、CMake/Ninja 和 LVGL 9.5.0 源码；现有脚本使用项目 ESP-IDF 工具环境。如果 LVGL 不在默认位置，指定路径：

```powershell
pwsh -File tools/build_demo.ps1 -LvglDir "D:\path\to\lvgl" -Run -ContentRoot "dist/littleworld-v51-sd/littleworld"
```

### Linux 无窗口模拟器与核心测试

```bash
LW_SANITIZE=1 bash tools/run_host_tests.sh
bash tools/run_headless.sh
```

原生无窗口测试会构建模拟器并执行 CTest，缺少 LVGL 时脚本可获取固定的 v9.5.0 源码。需要 Git、C/C++ 工具链及 CMake。

### ESP32-P4 固件

在 ESP-IDF 5.5.5 和正确的板卡工具链环境中：

```powershell
# Windows 离线版
pwsh -File tools/build_firmware.ps1
# Windows Wi-Fi 版
pwsh -File tools/build_wifi_firmware.ps1
```

```bash
# Linux 离线版（已激活 ESP-IDF 环境）
bash tools/build_firmware.sh
```

公开示例 SD 卡资源位于 [dist/littleworld-v51-sd/littleworld](dist/littleworld-v51-sd/littleworld)。客厅部分完整资源可按 [美术恢复清单](docs/V51_ART_INVENTORY.md) 从 V4 公开发行包复制。固件构建与写卡前务必确认板卡版本和资源契约；不要将构建通过当成刷机或硬件验收通过。

### 启动 Studio

Windows 可双击 `studio/Start-Studio.bat`；其他平台在安装 Node.js 22.18 或更新版本后执行：

```bash
cd studio
npm ci
npm run build
npm start
```

在浏览器打开 `http://127.0.0.1:4317`。设备导出另外需要 Python 及图片转换等依赖，见 [Studio README](studio/README.md)。

## 开发路线

| 阶段 | 内容 | 进度 |
| --- | --- | --- |
| V5.1 | 纪念礼物、客厅、庭院、基础服务 | 已合入 main |
| V5.2 天气 | 五种天气与昼夜环境、风、植物动态、雨滴、湿地及倒影 | 开发目标 |
| V5.2 生态 | 环境驱动的生物种群、宠物避雨和恢复活动 | [独立模型分支](https://github.com/Start66613/littleworld/tree/feature/v52-ecology-model) |
| 后续 | 世界事件、季节变化、植物成长、随机访客 | 规划，尚未实现 |

天气功能目前仅有实验性数据服务：通过 HTTPS 访问 ipapi.co 与 Open-Meteo；定位为公网 IP 的近似城市估算，并非 GPS。当前 Wi-Fi 原型会自动进行此查询，用户启用控制与手动城市覆盖尚需实现。天气数据缓存为运行内存缓存，断电不保留，国内网络可用性及 Wi-Fi 版实板联网仍需验证。

[天气服务设计与限制](docs/V51_LIVE_WEATHER.md) · [生态模型 CI](https://github.com/Start66613/littleworld/actions/runs/47741930626)

## 验证状态与贡献

- [Linux 核心及原生模拟器 CI](https://github.com/Start66613/littleworld/actions/runs/47740867102)：通过（集成提交 `e126b45`）。
- [ESP32-P4 离线固件 CI](https://github.com/Start66613/littleworld/actions/runs/47740867106)：通过（同一集成提交）。
- [联合集成 PR #2](https://github.com/Start66613/littleworld/pull/2)：已合入 main。
- Wi-Fi 固件中新天气模块、长期实板渲染与联网稳定性：仍需验证。

新功能建议从最新 main 创建 feature 分支，分阶段提交并通过测试后合并。不要提交私人照片、情书、Wi-Fi 密码、密钥、私人存档、Flash 备份及无关构建缓存。

## 仓库目录

```text
firmware/
  components/
    lw_core/      核心时间与业务模型
    lw_ui/        LVGL 界面、客厅、庭院、动画
    lw_engine/    时间与场景模型
    lw_net/       Wi-Fi、时间及音频服务模型
    lw_weather/   实验性天气数据后端
    lw_content/   纪念内容
    lw_storage/   资源读取与存储
    lw_system/    系统设置与硬件服务
host/             Windows/Linux 原生模拟器
studio/           本地内容编辑器
assets/           美术源与运行资源
dist/             公开示例 SD 卡资源
tests/host/        核心与后端测试
tools/             构建、测试、资源转换
docs/             使用说明与技术文档
reports/          验收记录与历史截图
```

## 文档与历史版本

| 文档 | 入口 |
| --- | --- |
| V5.1 使用与构建 | [我们的小家](docs/V51_OUR_LITTLE_HOME.md) |
| 内容编辑与导出 | [Studio 指南](docs/V5_CONTENT_GUIDE.md) |
| 美术资源 | [资源清单](docs/V51_ART_INVENTORY.md) |
| V5.1 测试 | [验收报告](reports/v51/TEST_REPORT.md) |
| 天气后端 | [设计与限制](docs/V51_LIVE_WEATHER.md) |
| 历史版本 | [完整历史 README](docs/README_HISTORY.md) |

旧版 RPG、小游戏及桌面系统仍保有独立构建与测试入口，未纳入默认 V5.1 界面。历史入口：[V5.0](docs/V5_PRODUCT.md) · [V4.25](reports/v4-25/RELEASE.md) · [V4](reports/visual-v4/README.md) · [OS 2.0](docs/design/SYSTEM_DESIGN.md)。

## 许可与致谢

项目代码采用 [MIT License](LICENSE)。Noto Sans SC 字体采用 SIL OFL 1.1，见 [字体许可](firmware/components/lw_ui/fonts/OFL.txt)。天气数据来自 [Open-Meteo](https://open-meteo.com/)（使用条件见其服务条款），近似定位来自 [ipapi.co](https://ipapi.co/)。

感谢 ESP-IDF、LVGL、Meowa 与相关开源工具；第三方美术、字体及服务遵循各自授权，不因代码采用 MIT 而自动改变其授权范围。

---

<div align="center">

**Little World — A little home, a lifetime of memories.**

愿这个小家，随着我们一起长大。

</div>
