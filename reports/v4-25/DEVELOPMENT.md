# Little World V4.25 持续开发记录

## 2026-11-24 · 基线与产品决策

- 目标硬件为 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B（1024×600，rev3_x）。这是两个人共用的私人桌面世界，日常陪伴、收集和纪念使用同一套本地数据与界面。
- 已检查 GitHub 公共仓库的 37 个远端分支、全部分支头、提交图、历史开发与板测报告，以及目标分支的 `AGENTS.md`。`main@8af0637` 是全部远端分支的祖先。详细分叉计数见下表。
- 开发基线为 `test/muse-gift@0ed00ec`，相对 main 领先 144 个提交，包含早期板测、场景引擎、V4.5 渲染工作大部分、待机、可恢复礼物序章、音轨和冒险入口。独立分支为 `codex/v4-25-little-world-almanac`。PR 应以 `test/muse-gift` 为比较基准。
- `wip/wifi-hosted@f6e7954` 直接继承礼物版本，增加 16 个提交，但体验依赖被 Git 忽略的第三方组件缓冲池补丁。保留它用于后续 Wi-Fi 验证。特别复核 `0e06ae6` 中可独立移植的宠物衰减与已存在的顶栏更新优化。
- 评估三条路线。扩展完整 RPG 地图需要更多场景图、碰撞和资产验证。私人相册与导入向导需要 SD 下载闭环以及实板权限与性能验证。选择「微光手札」，每日从三条小路中选一条，景色随设备时间变化，选定的纪念物长期累积，错过一天没有惩罚。它可以复用系统时钟、持久化和回忆入口，并使用可内置的原创素材。
- 参考《动物森友会》的现实时间与日常发现，《星露谷物语》的季节性收藏与家庭感，以及拓麻歌子的照顾回馈。主题、文字和美术均由本项目提供。 [Nintendo](https://animalcrossing.nintendo.com/new-horizons/explore/) · [Stardew Valley](https://www.stardewvalley.net/about/) · [Tamagotchi](https://tamagotchi-official.com/us/series/original/item/01_795/)
- 第一轮目标为 Linux 实际渲染基线、ESP32-P4 编译基线、核心存档和玩法、美术与触摸界面。第二轮目标为低频渲染刷新、离线时钟和宠物日常，随后用截图、资源检查和回归迭代。
- 远端读取正常。Git 推送试运行与 GitHub 创建分支均返回 HTTP 403。有效工作在本分支按阶段提交，等待可用的 GitHub 写入路径。
- 接续时运行 `git status --short --branch`、`git log --oneline origin/test/muse-gift..HEAD` 并查阅本页后续记录。原 Windows 入口见 `README.md`；新增云端命令随各阶段记录更新。

| 分支 | main 独有 | 分支独有 |
| --- | ---: | ---: |
| `agent/codex-meowa-challenge` | 0 | 8 |
| `agent/dsh-v4-1-backend-sprint` | 0 | 50 |
| `agent/dsh-v4-3-engine` | 0 | 51 |
| `agent/littleworld-os-v2` | 0 | 12 |
| `agent/littleworld-studio-v1` | 0 | 28 |
| `agent/muse-ambient-home` | 0 | 128 |
| `agent/muse-cloud-audit` | 0 | 123 |
| `agent/muse-night-2026-11-09` | 0 | 124 |
| `agent/muse-night-2026-11-10` | 0 | 129 |
| `agent/muse-wifi-landing` | 0 | 127 |
| `agent/os-v2-experience-v3` | 0 | 19 |
| `agent/os-v2-rpg-integration` | 0 | 12 |
| `agent/pixel-duo` | 0 | 3 |
| `agent/ui-v2` | 0 | 1 |
| `agent/v43-integration-support` | 0 | 49 |
| `agent/visual-v4-2-polish` | 0 | 47 |
| `agent/visual-v4-meowa-motion` | 0 | 38 |
| `art-assets` | 0 | 2 |
| `art/meowa-c1-pair` | 0 | 1 |
| `audit/meowa-capability` | 0 | 7 |
| `backup/round2-final-2026-11-08` | 0 | 10 |
| `fix/os-v3.2-display-wifi-offline` | 0 | 34 |
| `integration/os-v3-p4-combined` | 0 | 28 |
| `integration/os-v4-3-board-smoke` | 0 | 73 |
| `integration/os-v4-p4-unified` | 0 | 44 |
| `integration/p4-backend-bringup` | 0 | 13 |
| `integration/p4-connectivity-services` | 0 | 16 |
| `main` | 0 | 0 |
| `perf-optimization-2026-11-08` | 0 | 13 |
| `perf/v4-4-fluidity-overhaul` | 0 | 75 |
| `perf/v4-5-render-engine` | 0 | 116 |
| `release/os-v3.1-stable` | 0 | 31 |
| `rpg/meowa-v3` | 0 | 5 |
| `rpg/meowa-v3-phase2` | 0 | 6 |
| `test/muse-ambient` | 0 | 138 |
| `test/muse-gift` | 0 | 144 |
| `wip/wifi-hosted` | 0 | 160 |

## 交付检查点

- `ccaba64` 确定礼物版本基线；`81c3d52` 完成手札规则和双槽记录；`56843ef` 修复宠物衰减与时钟切换；`a68a6b7` 集成手札、日夜场景和手动校时；`25c96e3` 固定固件构建与版本；`519d68b` 增加 Linux 模拟器和回归。
- 固件使用上述提交交叉编译。Linux CTest 7/7、OS 729 项、纯 C ASan/UBSan 15 套、字体和原创美术重建检查通过。详见 [中文开发报告](RELEASE.md)。
- Git / GitHub REST / GitHub 连接器均返回 403。云端仓库挂载变更已保存，执行器反馈 `runtime_update_failed`。当前没有远端开发分支或 PR。源文件、测试、预览和报告作为 Git 成果包交付。
- 接续优先事项为 P4 真机开机、离线设时、连续进入手札的帧耗时与 PSRAM 水位、断电重启后收藏完整性，然后进行 Wi-Fi 分支的独立回归。
