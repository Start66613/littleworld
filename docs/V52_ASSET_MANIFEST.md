# V5.2 素材清单（ASSET MANIFEST）

本文件记录**正式运行素材**及其生成、转换、打包方式。
原始生成素材、失败候选、正式运行包和展示资源分开管理：
原始素材在 `assets-src/courtyard-2026-12-06/`，正式运行包在 `dist/littleworld-v51-sd/littleworld/`。

## 0. 状态图例

| 标记 | 含义 |
|---|---|
| `已导入` | 已在正式运行包中，设备会加载 |
| `已生成·未导入` | Meowa 已返回并通过本地转换，但尚未进正式包 |
| `计划中` | 只有方案与报价，**未提交收费任务** |
| `已验收` | 已通过视觉验收（未验收不得写合格） |

## 1. 庭院正式运行包（已导入）

- 文件：`dist/littleworld-v51-sd/littleworld/courtyard.lwfa`
- 格式：`LWFA0001`，version 1，**28 条记录**
- 字节：**8,236,932**
- SHA-256：`28da911be6e0f241134d6a80cba68ee291ee2e84a907c1fc3dd5ab8051cf807f`
- 与 `assets-src/courtyard-2026-12-06/motion-v2/littleworld/courtyard.lwfa` **逐字节一致**（已实测）
- 固件上限：`lw_v51_courtyard.c` 的 `PACK_LIMIT = 8 MiB = 8,388,608`
- **剩余空间：151,676 字节（≈148 KiB）**

底图：

| 文件 | 格式 | 尺寸 | 字节 | SHA-256 |
|---|---|---|---|---|
| `courtyard-day.lwr` | `LWSR0001` + 小端 RGB565 | 1024×600 | 1,228,816 | 见 `assets-src/courtyard-2026-12-06/repair/review/verification.json` |
| `courtyard-night.lwr` | 同上 | 1024×600 | 1,228,816 | 同上 |

### 1.1 现有 28 条动画记录

| name | frames | 尺寸 | 锚点 | frame_ms | 像素格式 | 每帧字节 | 片段字节 |
|---|---|---|---|---|---|---|---|
| `cat` | 1 | 69×72 | (33, 70) | 500 | RGB565+A8 | 14,904 | 14,904 |
| `dog` | 1 | 108×76 | (53, 74) | 500 | RGB565+A8 | 24,624 | 24,624 |
| `slime` | 1 | 52×41 | (25, 39) | 500 | RGB565+A8 | 6,396 | 6,396 |
| `dragon` | 1 | 308×144 | (153, 71) | 500 | RGB565+A8 | 133,056 | 133,056 |
| `cat.walk` | 4 | 77×82 | (37, 74) | 115 | RGB565+A8 | 18,942 | 75,768 |
| `cat.left` | 4 | 77×82 | (39, 74) | 115 | RGB565+A8 | 18,942 | 75,768 |
| `dog.walk` | 5 | 120×88 | (59, 81) | 115 | RGB565+A8 | 31,680 | 158,400 |
| `dog.left` | 5 | 120×88 | (60, 81) | 115 | RGB565+A8 | 31,680 | 158,400 |
| `cat.idleL` | 1 | 69×72 | (35, 70) | 500 | RGB565+A8 | 14,904 | 14,904 |
| `dog.idleL` | 1 | 108×76 | (54, 74) | 500 | RGB565+A8 | 24,624 | 24,624 |
| `dragon.glide` | 3 | 256×144 | (128, 72) | 500 | RGB565+A8 | 110,592 | 331,776 |
| `couple.day` | 6 | 148×30 | (74, 15) | 650 | RGB565+A8 | 13,320 | 79,920 |
| `couple.night` | 6 | 148×30 | (74, 15) | 650 | RGB565+A8 | 13,320 | 79,920 |
| `dog.stand` | 16 | 124×94 | (65, 86) | 125 | RGB565+A8 | 34,968 | 559,488 |
| `dog.rest` | 16 | 138×88 | (76, 80) | 125 | RGB565+A8 | 36,432 | 582,912 |
| `dog.rise` | 15 | 136×95 | (74, 87) | 80 | RGB565+A8 | 38,760 | 581,400 |
| `dog.jump` | 12 | 140×156 | (70, 148) | 75 | RGB565+A8 | 65,520 | 786,240 |
| `cat.stand` | 16 | 90×84 | (50, 76) | 125 | RGB565+A8 | 22,680 | 362,880 |
| `cat.rest` | 16 | 94×74 | (54, 65) | 125 | RGB565+A8 | 20,868 | 333,888 |
| `cat.rise` | 25 | 96×85 | (53, 76) | 80 | RGB565+A8 | 24,480 | 612,000 |
| `cat.jump` | 12 | 98×152 | (52, 144) | 75 | RGB565+A8 | 44,688 | 536,256 |
| `slime.stand` | 16 | 76×53 | (37, 45) | 125 | RGB565+A8 | 12,084 | 193,344 |
| `slime.walk` | 13 | 80×109 | (39, 101) | 75 | RGB565+A8 | 26,160 | 340,080 |
| `dragon.flap` | 8 | 216×210 | (108, 156) | 125 | RGB565+A8 | 136,080 | 1,088,640 |
| `boy.day` | 6 | 120×123 | (4, 4) | 100 | RGB565+A8 | 44,280 | 265,680 |
| `boy.night` | 6 | 120×123 | (4, 4) | 100 | RGB565+A8 | 44,280 | 265,680 |
| `girl.day` | 6 | 124×123 | (4, 4) | 100 | RGB565+A8 | 45,756 | 274,536 |
| `girl.night` | 6 | 124×123 | (4, 4) | 100 | RGB565+A8 | 45,756 | 274,536 |

合计载荷：**8,236,020** 字节。

> 生成来源：`assets-src/courtyard-2026-12-06/motion-v2/build_motion_pack.py`
> （基线 `repair/littleworld/courtyard.lwfa`，SHA-256 `cf38bd7f…`，剔除 `slime.walk` 后重建）
> 记录与验证：`motion-v2/review/pack-report.json`、`repair/review/verification.json`

### 1.2 记录约束（读 `lw_v51_courtyard.c: find_clip()` 与 `build_repaired_courtyard.py: parse()` 得到）

| 约束 | 值 |
|---|---|
| 宽 / 高上限 | 512 / 384 |
| 帧数 | 1–32 |
| `frame_ms` | 20–2000（`parse()` 只校验 ≥20） |
| `offset` | 必须为偶数，且 ≥ 头 + 全部记录 |
| 多帧片段 | `w*h*3` 必须为偶数（即 `w*h` 为偶数） |
| 记录数 | ≤ 48 |
| 单帧字节（`lw_assets.c`） | ≤ 1,250,000 |
| 每帧像素格式 | RGB565 平面 + A8 平面 |

## 2. 现有 Meowa 任务账本（历史，本轮未新增）

`assets-src/courtyard-2026-12-06/motion-v2/jobs.json`：**18 笔，合计 430 积分**。

| 类别 | 任务 | 单价 | 关键参数 |
|---|---|---|---|
| 生物动作（14 笔） | dog/cat/slime/dragon 的 stand / rest / rise / jump / hop / flap，含 3 个 padded 变体 | 25（16 帧）/ 35（24 帧） | `anim v2 --style-mode hd --quality medium --alpha-mode soft --auto-scale-to-input --remove-bg standard --remove-bg-batch-size 8 --no-optimize-prompt` |
| 人物头部局部动画（4 笔） | boy/girl × day/night | 15 | `anim v2 --local-region …`（**提交参数未入库**，见 §4） |

> 这是**历史账本**，不是当前可用余额，也不代表新任务仍获 430 积分授权。

## 3. V5.2 计划素材（**计划中，未提交任何收费任务**）

### 3.1 天气底图

| weather | scene | day/night | 现状 | 计划模块 | 报价 | 状态 |
|---|---|---|---|---|---|---|
| 晴 | 庭院 / 客厅 | day | 已有 `courtyard-day.lwr` / `daily-room-day.lwr` | 复用 | 0 | 已导入 |
| 晴 | 庭院 / 客厅 | night | 已有 `courtyard-night.lwr` / `daily-room-night.lwr` | 复用 | 0 | 已导入 |
| 多云 | 庭院 / 客厅 | day | 缺 | `tools edit`（image-2.5 / 1K / standard / `--strict`） | 3 × 2 | 计划中 |
| 阴天 | 庭院 / 客厅 | day | 缺 | 同上 | 3 × 2 | 计划中 |
| 雨天 | 庭院 / 客厅 | day | 缺 | 同上 | 3 × 2 | 计划中 |
| 雷雨 | 庭院 / 客厅 | day | 缺 | 同上 | 3 × 2 | 计划中 |
| 落日 | 客厅 | dusk | 已有 `daily-room.lwr` | 复用 | 0 | 已导入 |

### 3.2 局部环境动画

| animation | scene | 区域（实测坐标） | 尺寸 | 计划模块 | 报价 | 状态 |
|---|---|---|---|---|---|---|
| 顶簇藤蔓风动 | 庭院 day | `{"x":272,"y":8,"width":272,"height":136}` | 272×136 | `anim v2 --local-region` | 20 | 计划中 |
| 木柱藤蔓风动 | 庭院 day | `{"x":816,"y":8,"width":88,"height":192}` | 88×192 | 同上 | 20 | 计划中 |
| 窗下花箱风动 | 庭院 day | `{"x":20,"y":184,"width":248,"height":64}` | 248×64 | 同上 | 20 | 计划中 |
| 水坑倒影与涟漪 | 庭院 雨天 | `{"x":384,"y":538,"width":224,"height":58}` | 224×58 | 同上 | 20 | 计划中 |
| 窗玻璃雨滴 | 客厅 day | `{"x":24,"y":46,"width":190,"height":68}` | 190×68 | 同上 | 20 | 计划中 |

> 区域坐标是在 `courtyard-day.lwr` / `daily-room-day.lwr` 解码后的 1024×600 画面上量的，
> 全部满足官方局部模式约束（≥16×16、长宽比 ≤4:1、Pixel 加 8px 边距后长边 ≤320px）。
> **这些坐标还没有经过任何真实生成验证。**

### 3.3 生态生物

| species | 现状 | 计划模块 | 报价 | 状态 |
|---|---|---|---|---|
| 蝴蝶 / 蜻蜓 / 蜗牛 静态精灵 | 缺 | `image generate`（image-2.5 / 1K / `--remove-bg standard`） | 1 × 3 | 计划中 |
| 蝴蝶扇翅 / 蜻蜓悬停 / 蜗牛爬行 循环 | 缺 | `anim v2 --frames 8` | 20 × 3 | 计划中 |
| 萤火虫 | 已有粒子效果 | **复用现有**，不新建 | 0 | 已导入 |

> `lw_ecology` 只提供**种群预算**，不提供精灵与渲染。

## 4. 已知缺口（必须记录，不得掩盖）

1. **4 笔人物局部动画的提交参数没有入库**：`jobs.json` 只有 `name` / `job_id` / `cost`，
   `submit_actions.py` 只覆盖 8 笔生物动作。`--local-region` 的实际坐标、prompt、
   resolution、style-mode **无法从仓库恢复**。
2. 局部区域输出与场景的对应关系是**本次实测反推**的，不是官方记录：
   - 输出画布 = 区域 + 两侧 8px 边距（boy 178×179、girl 180×179）
   - 输出画布左上角对应场景 `(region.x - 8, region.y - 8)`
   - 验证方法：把补丁合成回 `.lwr` 解码场景后做像素差分（见 §5）
3. **两个输出的帧数与时序不一致**：`01_primary.webp` 16 帧 / 1625 ms，
   `02_auxiliary_baked_patch_path_0.webp` 14 帧 / 1422 ms，**不能逐帧互相对应**。
4. **Pillow 读不到这些 WebP 的逐帧时长**（`frame.info['duration']` 为 `None`），
   必须直接解析 WebP 的 `ANMF` 块才能拿到 101–102 ms/帧。
5. 庭院包只剩 **≈148 KiB** 空间，上面任何一条新片段都放不进去 → 需要独立环境资源包。

## 5. 局部区域补丁的验证方法（本轮实测有效）

1. 用 `.lwr` 解码出 1024×600 场景（不是交付 PNG，也不是 2048×1152 母版）。
2. 把补丁按推定位置合成回场景。
3. 与原场景做像素差分，确认变化包围盒只落在预期位置。
4. 上一任的 `motion-v2/review/humans-day-*.png` 就是这种合成图；
   实测 `humans-day-3.png` 与 `.lwr` 解码场景只差 **12,309 像素**，
   包围盒 `(420,145)–(648,265)`，与 `lw_v51_courtyard.c: animate_faces()` 的
   `(420,145)` / `(532,150)` + 锚点 `(4,4)` 完全吻合。

## 6. 免费本地能力（0 积分，已实测）

| 能力 | 工具 | 实测结果 |
|---|---|---|
| 雨 / 风 / 雷 / 水滴 / 鸟鸣 音效 | `audio sfx-download`（synth） | 6 个 WAV，`charged: 0` |
| 涟漪 / 雨 / 闪电 特效 | `vfx/cli.cjs` | `water/ripples`、`weather/rain` 均渲染成功 |
| 调色板重映射 | `scripts/palette-remap.py` | 90 个内置调色板 |
| 连通域切分 | `scripts/split-components.py` | `--help` 正常 |
| 法线贴图 | `scripts/normal-map.py` | 需 numpy/scipy/Pillow，已装 |

> `weather/rain` 的 alpha 最小值为 76（天空底色被烘焙进去），**不是可直接叠加的透明层**。
