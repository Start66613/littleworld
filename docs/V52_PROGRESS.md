# V5.2 进度与交接（PROGRESS）

> 每个阶段更新一次。任何 Agent 接手时先读本文件，再读 `docs/V52_ASSET_MANIFEST.md`。

## 1. 当前状态

| 项 | 值 |
|---|---|
| 分支 | `feature/v52-living-weather` |
| 本地 HEAD | 见 `git log --oneline -1`（阶段一提交） |
| 上游 | `origin/feature/v52-living-weather` |
| 基线 | `origin/main` = `189078cf9d51845db2060e6aeadc724bc32d1486` |
| 已整合 | `origin/release/v5-1-our-little-home` = `8465f5d7c3904b57b18dc0cc580e50fd6e17ade6`（merge commit，无冲突） |
| 未整合 | `origin/feature/v52-ecology-model` = `6d967d18086b37018efcb3ce5694361fdb49cbd8`（阶段五再合） |
| 工作树 | 干净 |
| 开发机 | macOS 27.0.1（arm64），Apple clang 21.0.0 |

## 2. 阶段一：接手与学习（已完成）

### 2.1 Git

- 工作区原本是**空仓库**（无 remote、无 commit、无未提交文件）→ 不存在覆盖他人工作的风险。
- 已加 `origin = git@github.com:Start66613/littleworld.git`。
- **网络事实**：本机 `github.com:443` 不可达（DNS 解析到 `57.155.223.240`，TCP 失败），
  但 `github.com:22`（SSH）、`api.github.com`、`codeload.github.com` 可用。
  → 所有 git 操作必须走 **SSH**；`git fetch --all` 会在大分支上超时，应按分支逐个拉取。
- `feature/v52-living-weather` 原本停在 `e126b45`，是 `main` 的祖先 → 已 `--ff-only` 到 main。
- `release/v5-1-our-little-home` 与 main 分叉：release 领先 3 个提交、落后 7 个。
  已用普通 merge 整合，**main 侧 0 冲突**；`firmware/`、`README.md`、`AGENTS.md`、
  `docs/meowa/` 与 `origin/main` 逐字节相同（已用 `git diff --stat` 验证）。

### 2.2 Meowa Skill

- 目录 `~/.codex/skills/game-assets`，版本 **2026.12.06.1**，
  commit `9947778fab5d5e4e9eae7fdf5cf5b5a8fc47475d`（与官方 main 最新一致，无更新）。
- `release.json` 声明的 **64 个文件 SHA-256 全部匹配**。
- venv：`~/.codex/venvs/meowa`（Python 3.12.14 + requests / Pillow / numpy / scipy）。
- 认证：`~/.codex/skills/game-assets/.env`（`MEOWA_API_KEY`，权限 600，该目录非 git 仓库）。

### 2.3 积分

| 项 | 值 |
|---|---|
| 当前余额 | **504**（全部 `paid`，永不过期；`trial` 0、`subscription` 0） |
| 优惠券 | 无 |
| 本轮已消费 | **0** |
| 历史账本 | `motion-v2/jobs.json` 18 笔 / 430 积分（旧 CLI 时期，非本轮授权） |
| 免费额度 | `account free-credits` 显示 `claimed_today: true`，下次可领 `2026-12-08T00:00:00+08:00`。**本轮不领取任何权益。** |

## 3. 已完成任务

- [x] 同步仓库、核对 44 个分支、整合 release 交接素材（127 文件 / 95.2 MiB + 26 张截图 + 文档）
- [x] 安装并校验 Meowa 官方 Skill（64/64 哈希）
- [x] 实测新版 CLI 的 24 笔 `--quote`（不上传、不扣费）
- [x] 实测免费本地能力：离线 synth 音效 6 个（`charged: 0`）、VFX `water/ripples` 与 `weather/rain`
- [x] 实测局部区域输出规格（见 §5）
- [x] macOS 上跑通宿主纯 C 测试与 ASan/UBSan
- [x] 验证生态模型分支的主机测试可编译通过
- [x] 写 `docs/V52_ASSET_MANIFEST.md`
- [x] 阶段二：统一环境模型 `lw_environment`（纯 C + 101 项测试）
- [x] 阶段二：`lw_weather` 补 P0 缺口（启用开关 / 手动城市覆盖 / 风向与阵风）

## 4. 最新测试结果（macOS / Apple clang 21.0.0）

### 4.1 `bash tools/run_host_tests.sh` — 全部通过

| 套件 | 结果 |
|---|---|
| core | 164 checks, 0 failures |
| almanac | 4523 checks, 0 failures |
| app state | 25 checks, 0 failures |
| engine | 268 checks, 0 failures |
| duo | 82 checks, 0 failures |
| rpg | 336 checks, 0 failures |
| store | 29 checks, 0 failures |
| system | 22 checks, 0 failures |
| stress | 2035 checks, 0 failures |
| diag | 132 checks, 0 failures |
| recovery | 150 checks, 0 failures |
| fault scheduler | 157 checks, 0 failures |
| content | 178 checks, 0 failures |
| Wi-Fi bridge | 153 checks, 0 failures |
| reminders | passed |
| weather model | 22 checks passed |
| environment model | 101 checks passed |

### 4.2 `LW_SANITIZE=1 bash tools/run_host_tests.sh` — 全部通过

> 修了一个真实可移植性问题：脚本无条件加 `-fno-pie -no-pie`，
> Apple clang 判定为 unused argument，`-Werror` 直接让 ASan/UBSan **从来没在 macOS 上启动过**。
> 现在只在 `uname -s == Linux` 时加这两个参数，Linux CI 行为不变。

### 4.3 生态模型（未合并，仅验证）

`origin/feature/v52-ecology-model` 的 `lw_ecology.c` + `test_lw_ecology.c` 用 clang 编译运行：
`ecology policy, transition, bounds and determinism checks passed`。

### 4.4 明确**没有**验证的

- LVGL 原生模拟器（`tools/run_headless.sh` 要求 Linux 且需要 cmake；本机 **cmake / ninja / pkg-config 均未安装**，无 brew）
- ESP-IDF 固件构建（本机无 ESP-IDF）
- 任何实板数据

## 5. 本轮实测到的关键事实（会改变方案）

1. **庭院角色动作用的是 `--style-mode hd`，不是 pixel。**
   `motion-v2/submit_actions.py` 明确写 `--style-mode hd --quality medium --alpha-mode soft
   --auto-scale-to-input --remove-bg standard --remove-bg-batch-size 8 --no-optimize-prompt`。
   → V5.2 的植物/水坑/玻璃局部动画**不应机械套用 pixel 模式**，要按原画风格与既有成功案例选。
2. **局部区域输出画布 = 区域 + 两侧 8px 边距，不是整幅 1024×600。**
   实测 boy 178×179、girl 180×179；输出左上角对应场景 `(region.x - 8, region.y - 8)`。
3. **两个输出不能逐帧对应**：`01_primary.webp` 16 帧 / 1625 ms（完全不透明），
   `02_auxiliary_baked_patch_path_0.webp` 14 帧 / 1422 ms（带羽化 alpha）。
4. **Pillow 读不到这些 WebP 的逐帧时长**（`duration` 为 `None`），
   必须解析 `ANMF` 块（101–102 ms/帧）。任何转换工具都要改。
5. **`courtyard-day-master.png` 是 2048×1152，不是 1024×600。**
   交付版 `courtyard-day.png` 与 `.lwr` 解码结果也不一致 → 合成验证必须以 **`.lwr` 解码**为准。
6. **庭院包只剩 151,676 字节**（8,236,932 / 上限 8,388,608）→ 新环境动画必须走独立资源包。
7. **庭院真机性能仍未收口**：`reports/v51/TEST_REPORT.md` 记录的「Codex 庭院版·卡上旧素材」
   是 281 帧 / 16,714 px/帧 / **平均 19.3 ms / 最大 58.9 ms / 82 帧 >17 ms**，
   且明确标注「写卡后未复测，不能据此判定庭院回归」。
   → 在庭院基线收口之前叠加更多动态区域有明确风险。

## 5b. 阶段二：天气逻辑（已完成模型层）

### 5b.1 新组件 `lw_environment`（纯 C，无 LVGL / 无 I/O / 无分配 / 无墙钟）

`firmware/components/lw_environment/`：

- **诚实的分类**：`lw_env_sky_t` 把 WMO 细分为 clear / partly-cloudy / cloudy /
  **overcast** / fog / drizzle / rain / heavy-rain / freezing / snow / thunderstorm / unknown。
  原来的 `lw_weather_classify()` 把 WMO 3（阴天）并进了 CLOUDY，V5.2 需要独立的阴天状态。
- **美术状态与真实天气分离**：`lw_env_art_t` 只有五种已交付美术。
  雾、冻降水、雪、未知一律回退到 `LW_ENV_ART_OVERCAST`（中性），
  **绝不回退成晴天**；`lw_env_art_is_fallback()` 让调用方知道这是回退。
- **连续量**（全部 0..1000，与 `lw_ecology` 输入契约一致）：
  `cloud_cover` / `wind_speed` / `wind_gust` / `wind_dir_deg` / `rain` /
  `light` / `warmth` / `wetness` / `puddles` / `thunder_level`。
- **渐变**：每个量有独立的上升/下降速率上限，所以「下雨」是
  云量↑ → 光线↓ → 风↑ → 雨滴出现 → 地面湿润 → 水坑积水 的连续过程；
  雨停后 `wetness` 约 250 s 变干，`puddles` 约 17 分钟才排空。
- **观测只会把状态推高，不会推回平静**：`wind_kmh` / `precipitation_mm` /
  `wind_gust_kmh` 只在高于美术基线时生效，晴天 + 45 km/h 依然显示强风。
- **模式**：`OFF` / `AUTO` / `MANUAL`。`AUTO` 且无可用观测时回退到阴天（中性）。
- **追赶上限**：`LW_ENV_MAX_CATCHUP_SECONDS = 600`，待机回来不会重放几小时的雨。
- 测试 `tests/host/test_lw_environment.c`：**101 项**，普通与 ASan/UBSan 均通过。

### 5b.2 `lw_weather` 的 P0 缺口（已补）

| 缺口 | 修复 |
|---|---|
| **没有启用控制**：Wi-Fi 构建下 `lw_weather_start()` 直接开始向 `ipapi.co` 发位置查询 | 新增 `lw_weather_set_enabled()` / `lw_weather_is_enabled()`，**默认关闭**；未启用时 worker 不发任何请求，只发布 `LW_WEATHER_DISABLED` |
| **没有手动城市覆盖** | 新增 `lw_weather_set_manual_location()` / `clear_manual_location()` / `manual_location_active()`；手动生效时**完全跳过 IP 定位**，并把旧城市数据置为无效 |
| **没有风向与阵风** | 快照新增 `wind_gust_kmh` / `wind_direction_deg`（负值 = 未上报，绝不当成「无风」或「北风」）；Open-Meteo 查询加上 `wind_direction_10m,wind_gusts_10m`，**这两个字段是可选的**，服务不返回时不会让整个预报失败 |
| **切换来源后仍显示旧城市** | 启用/手动状态发生跳变时重置位置缓存与退避，并置 `valid=false` |
| 手动城市名校验不可宿主测试 | 校验提到 `lw_weather_model.c` 的 `lw_weather_manual_location_valid()`，并新增 `LW_WEATHER_CITY_MAX`；拒绝空串、纯空白和超长名字 |

`tests/host/test_lw_weather.c` 从 13 项增加到 **22 项**。

### 5b.3 验证方式与限制

- `lw_weather.c` 的 Wi-Fi 分支在本机无法真正编译（无 ESP-IDF）。
  已用一组最小桩头文件（`/tmp/lwstubs`，**不入库**）做
  `-std=c11 -Wall -Wextra -Werror -fsyntax-only`，确认改动语法与类型正确。
- **这不等于固件构建通过**：`firmware-p4.yml` 的 CI 才是真验证，标记为 **CI 待验证**。
- 渲染层（LVGL）**尚未接入** `lw_environment`，按要求「先纯 C 模型 + 单元测试，再接渲染」。

## 6. 现有风险

| # | 风险 | 影响 |
|---|---|---|
| 1 | 庭院包仅剩 148 KiB | 新片段必须独立打包，需要新的 loader 或提高上限 |
| 2 | 庭院真机 19.3 ms 平均、82 帧 >17 ms 未收口 | 叠加环境动画会进一步恶化 |
| 3 | 4 笔人物局部动画的提交参数未入库 | 无法完全复现；只能靠实测反推 |
| 4 | 局部区域模式是否接受 1024×600 首帧未验证 | 约束只写在「加边距后裁剪区 ≤320px」 |
| 5 | `tools edit --strict` 不保证逐像素一致（历史有 22 积分的失败实证） | 天气底图必须实测尺寸/像素网格/热区 |
| 6 | 音频硬件 ES8311 不出声（`docs/AUDIO_BACKEND.md`） | 环境音效无法验收 |
| 7 | `lw_weather` 未接 UI（`docs/V51_LIVE_WEATHER.md`） | 五种天气目前没有数据源 |
| 8 | 闪电禁止高频闪烁（`AGENTS.md`） | 雷雨光照只能做缓慢渐变 |
| 9 | 本机无 cmake/ninja/ESP-IDF | 模拟器与固件构建只能靠 CI |
| 10 | `github.com:443` 不可达 | git 只能走 SSH |

## 6b. 事故记录：重复生成浪费 72 积分（2026-12-07）

接手时**只查了 GitHub 仓库的 `assets-src/`，没有查 Meowa 账户任务列表**。
下午那一任 Codex 生成的 V5.2 天气美术全部在账户里（311 笔任务），未上传仓库。
交接文档明确要求「检查已有任务和素材，避免重复生成」，这一步被漏掉了。

| 任务 | job_id | 积分 | 判定 |
|---|---|---|---|
| 雨天庭院底图（无伞） | `job_81cdc9d9235a46e6b181584c51fae5c9` | 12 | 重复，且不如已有的带伞版本 |
| 顶簇藤蔓局部循环 | `job_58223a39bafd4cc0aa6e809bf0b5be23` | 20 | 重复 |
| 水坑波纹 | `job_336a27722eb941d0a883530d047448e1` | 20 | 重复且更差（干石板上的线框涟漪，无水体无倒影） |
| 客厅玻璃雨滴 | `job_0f26c2d203f34afa9522d68f4ba8be51` | 20 | 重复（已有 297×272 的更大版本） |
| **合计** | | **72** | 余额 504 → 432 |

完整记录：`build/meowa-study/ledger/WASTED_CREDITS.md`（该目录被 git 忽略）。
账户资产清单：`docs/V52_ASSET_MANIFEST.md` §2。

**纠正措施**：停止一切收费提交；任何生成前必须先跑
`"$PY" "$CLI" jobs --limit 100 --offset 0 --json` 并对未知 job 逐个 `poll` 下载查看。

## 6c. 雨景闭环（2026-12-07，已打包并合成验证）

撑伞雨天庭院已可直接运行，素材在 `assets-src/courtyard-rain-2026-12-07/`。

| 项 | 来源 | 积分 |
|---|---|---|
| 昼雨底图 `job_de8179d0`、夜雨底图 `job_3e97bc49` | 账户已有 | 0 |
| 4 段头部眨眼（昼/夜 × 男/女） | **本轮新生成** | **60** |
| 2 条呼吸条 | 本地生成（复用现有 alpha，只换颜色） | 0 |
| `rain.lwfa` 6 条记录 1,359,184 B + 两张 `.lwr` 各 1,228,816 B | 本地打包 | 0 |

余额：432 → **372**。

**为什么必须重新生成头部**：撑伞底图把两人完整画进了背景，
旧的 `boy.day` / `girl.day` 贴上去会叠出第二颗头。

**省下的 30 积分**：夜雨头部片段做在 `job_f28f356e` 上，
实测两张夜雨底图的头部区域几乎一致（仅 186 px 差异 >24），
合成到 `job_3e97bc49` 上无接缝，因此直接复用，没有再生成一次。

**仍未做**：固件接入（第三/第四张底图、按天气切换片段、位置改用新坐标）；
雨天环境动画体积过大暂未打包（详见 `assets-src/courtyard-rain-2026-12-07/README.md` §7）。

## 7. Meowa 任务

| 项 | 值 |
|---|---|
| 本轮提交 | **8 笔**：4 笔重复生成（§6b）+ 4 笔雨景头部眨眼（§6c） |
| 本轮消费 | **132 积分**：72 浪费 + 60 有效 |
| 已完成报价 | 24 笔（`build/meowa-study/ledger/quotes.jsonl`，该目录被 git 忽略） |
| 在途任务 | 无 |

## 8. 修改文件（阶段一 + 阶段二）

| 文件 | 说明 |
|---|---|
| `tools/run_host_tests.sh` | 平台守卫：`-fno-pie -no-pie` 仅在 Linux 加，修好 macOS 的 ASan/UBSan |
| `docs/V52_PROGRESS.md` | 本文件（新增） |
| `docs/V52_ASSET_MANIFEST.md` | 素材清单（新增） |
| （merge） | 整合 `release/v5-1-our-little-home` 的 153 个新文件 + 2 个修改 |
| `firmware/components/lw_environment/` | 新组件：`include/lw_environment.h`、`src/lw_environment.c`、`CMakeLists.txt` |
| `tests/host/test_lw_environment.c` | 新测试，101 项 |
| `firmware/components/lw_weather/include/lw_weather.h` | 启用开关、手动位置、风向/阵风、`LW_WEATHER_CITY_MAX` |
| `firmware/components/lw_weather/lw_weather_model.c` | `lw_weather_manual_location_valid()` |
| `firmware/components/lw_weather/lw_weather.c` | 启用闸门、手动位置、可选风向/阵风、非 Wi-Fi 桩 |
| `tests/host/test_lw_weather.c` | 13 → 22 项 |
| `firmware/main/CMakeLists.txt` | V5 分支 REQUIRES 增加 `lw_environment` |
| `tools/run_host_tests.sh` | 新增 environment 套件与 include 路径 |

## 9. 下一步行动（阶段三：最小动态场景闭环）

阶段二已完成模型层，剩下的是把模型接到渲染与 UI：

1. `lw_environment` 接入 `lw_v51_room.c` / `lw_v51_courtyard.c`（共享同一份环境状态）。
2. 天气设置页：自动 / 手动 / 关闭三档、启用开关、手动城市、缓存过期提示。
3. 特效质量三档（完整 / 精简 / 关闭）接到雨滴数量、粒子密度、动画帧率、同时活跃区域数。
4. 环境音效：先降采样（3 s 立体声 529 KB → 16 kHz 单声道约 96 KB），但 ES8311 仍未出声。
5. 最小动态场景闭环（阶段三）：雨天庭院底图、藤蔓风动、水坑倒影与涟漪、室内玻璃雨滴，
   资源转换、LVGL 局部动画接入、模拟器截图。
6. 生态对接（阶段五）：合入 `feature/v52-ecology-model`，把 `rain` / `wind` / `wetness`
   直接喂给它，不重复实现规则。

## 10. 美术批次（等授权）

先只跑批次 1（4 项，**63 积分**）：雨天庭院底图 3 + 顶簇藤蔓局部循环 20 +
水坑波纹与反射 20 + 客厅窗玻璃雨滴 20。
脚本与安全闸门见 `build/meowa-study/plan/run_first_batch.sh`
（未设 `LW_MEOWA_BUDGET` 时只打印不提交）。

**提交前必须先解决**：庭院包空间（§6-1）与庭院真机基线（§6-2）。

## 12. 阶段十二：声音（2026-12-08）

声音此前完全空着：`docs/AUDIO_BACKEND.md` 记录 ES8311 不出声，`lw_bgm` 只会播内嵌的一首曲子，
天气只是画面。这一阶段把音效接上了，而且**没花积分**。

### 12.1 素材从哪来

Meowa CLI 的 `audio` 子系统自带 **405 条 CC0 合成音效**，`audio sfx-download` 离线渲染免费
（返回 `charged: 0`）。取回来的 17 条是 44100 Hz 立体声，而板子的喇叭路径只吃
**22050 Hz 单声道 16 bit**，所以统一用 `tools/convert_sfx.py`（ffmpeg + `-ac 1 -ar 22050
-c:a pcm_s16le`）转码，落库清单见 `docs/v52/sfx.json`。该段记录的是历史版本；15 段旧音效已由可追溯的 CC0 素材替换，来源及 SHA256 见 `docs/v52/sfx-sources.json`。

| 类 | 文件 | 用途 |
|---|---|---|
| 环境 | `weather/wind.wav` `weather/rain.wav` | 循环底噪，跟着天气模型切换 |
| 环境 | `weather/thunder.wav` `weather/birds.wav` | 打雷一次性、白天鸟叫 |
| 交互 | `sfx/door-open` `door-close` `click` `notify` | 进院/回屋/壁灯/提醒 |
| 交互 | `sfx/dog-bark` `cat-meow` `slime-hop` | 点三只小动物 |
| 细节 | `sfx/step-water` `splash` `water-drop` `rain-drop` | 踩水、溅水、滴水 |

合计 15 条、**708.7 KiB**、0 积分。

### 12.2 播放器

`firmware/components/lw_backend/src/lw_sfx.c`：卡上读 WAV → PSRAM → `esp_codec_dev_write`。
设计约束写进头文件了——**从不阻塞调用方**（调用方是 LVGL 线程）、队列满就丢、没有 codec 就静音。
一次性音效与环境循环共用一个任务，一次性优先；循环同名不重启，所以可以每帧调用。

### 12.3 接线

院子是唯一有声音的场景，它按天气模型统一驱动画面和声音，两者不可能互相矛盾：

| 事件 | 声音 |
|---|---|
| 进院（资源装好那一帧） | `door-open` |
| 回屋 / 关闭院子 | `door-close` |
| 点壁灯 | `click` |
| 点小狗 / 小猫 / 史莱姆 | `dog-bark` / `cat-meow` / `slime-hop` |
| 天气是雨或雷雨 | 循环 `rain`，否则循环 `wind` |
| `thunder_level` 从 0 抬升 | 一次性 `thunder` |

### 12.4 验证

- 宿主 `--home-test`：**131 checks / 0 失败**，新增一条 `a one shot clip can be queued`。
- 宿主没有喇叭，所以这条只证明队列收下了片段——真正的发声只能在板子上验。
- **未验证**：真机出声、音量联动、雨声与画面节奏是否对得上。
