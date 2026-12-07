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
| weather model | 13 checks passed |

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

## 7. Meowa 任务

| 项 | 值 |
|---|---|
| 本轮提交 | **0 笔** |
| 本轮消费 | **0 积分** |
| 已完成报价 | 24 笔（`build/meowa-study/ledger/quotes.jsonl`，该目录被 git 忽略） |
| 在途任务 | 无 |

## 8. 修改文件（阶段一）

| 文件 | 说明 |
|---|---|
| `tools/run_host_tests.sh` | 平台守卫：`-fno-pie -no-pie` 仅在 Linux 加，修好 macOS 的 ASan/UBSan |
| `docs/V52_PROGRESS.md` | 本文件（新增） |
| `docs/V52_ASSET_MANIFEST.md` | 素材清单（新增） |
| （merge） | 整合 `release/v5-1-our-little-home` 的 153 个新文件 + 2 个修改 |

## 9. 下一步行动（阶段二：天气逻辑）

1. 审查 `firmware/components/lw_weather/`（编译、Wi-Fi 依赖、证书、系统时间、异常处理）。
2. 设计 `lw_environment`：天气类型 / 昼夜 / 云量 / 风向 / 风力 / 阵风 / 降雨强度 /
   环境光照 / 色温 / 地面湿润 / 积水 / 雷雨事件 / 特效质量等级，室内外共享。
3. WMO 分类：0 晴；1、2 少云/多云；3 阴；51–67、80–82 降水；95、96、99 雷暴；
   雪/雾/冻降水必须显式分类并回退，**不得当作晴天**。
4. 三种模式：真实天气自动 / 手动选择 / 关闭联网；**未经用户启用不自动发位置查询**。
5. 纯 C 模型 + 单元测试先行，再接渲染。
6. 阶段提交并推送。

## 10. 美术批次（等授权）

先只跑批次 1（4 项，**63 积分**）：雨天庭院底图 3 + 顶簇藤蔓局部循环 20 +
水坑波纹与反射 20 + 客厅窗玻璃雨滴 20。
脚本与安全闸门见 `build/meowa-study/plan/run_first_batch.sh`
（未设 `LW_MEOWA_BUDGET` 时只打印不提交）。

**提交前必须先解决**：庭院包空间（§6-1）与庭院真机基线（§6-2）。
