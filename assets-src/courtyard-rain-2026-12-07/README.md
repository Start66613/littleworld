# 撑伞雨天庭院素材（2026-12-07）

V5.2 雨景的**完整可运行素材**：两张底图 + 6 条动画记录。
所有画面均已合成验证，`review/` 里是从真实 `.lwr` + `.lwfa` 合成出来的验收图。

## 1. 底图（1024×600，与原庭院几何零偏差）

| 文件 | Meowa job | 说明 |
|---|---|---|
| `backdrops/courtyard-rain-day.png` | `job_de8179d0`（账户已有，0 积分） | 男女主角共撑一把伞，湿石板、水坑、倒影、雨线、落叶。**无宠物残留** |
| `backdrops/courtyard-rain-night.png` | `job_3e97bc49`（账户已有，0 积分） | 夜雨，壁灯亮。同样无宠物残留 |

几何验证：壁灯 / 长椅左端 / 栅栏三个地标模板匹配，全部 `dx=0, dy=0`。

## 2. 头部眨眼片段（**本轮新生成，60 积分**）

在撑伞底图上用 `anim v2 --local-region` 重新生成，因为撑伞底图把两人完整画进了背景，
旧的 `boy.day` / `girl.day` 片段贴上去会叠出第二颗头。

| 片段 | job | 底图 | 区域（场景坐标） | 积分 |
|---|---|---|---|---|
| `heads/rain-day-boy.webp` | `job_a58943aeb262433891a1bb691221828d` | 昼雨 | `{"x":416,"y":138,"width":116,"height":120}` | 15 |
| `heads/rain-day-girl.webp` | `job_879042c2fc8847a69fc102eae9acf8b0` | 昼雨 | `{"x":544,"y":144,"width":108,"height":118}` | 15 |
| `heads/rain-night-boy.webp` | `job_248d9d01ba264b0ca1f811b1e218f6a2` | 夜雨 | 同昼雨 | 15 |
| `heads/rain-night-girl.webp` | `job_e5d0985d953742cd87024f1a8cead23c` | 夜雨 | 同昼雨 | 15 |

参数：`--style-mode hd --quality medium --resolution 480p --frames 16
--animation-mode loop --remove-bg none --no-optimize-prompt`。

实测：每段 39 帧 / 1625 ms，循环接缝 0–1 px，补丁左上角对应场景
`(region.x - 32, region.y - 32)`（HD 边距 32），零偏差。

## 3. 呼吸条（**本地生成，0 积分**）

`tools/couple_breath_strip.py` 用**现有 `couple.day` 记录的 alpha 遮罩**，
只把颜色换成新底图，规格与现有完全一致：
148×30、6 帧、650 ms、锚点 (74,15)、场景位置 (459,263)、上移 1 px。
第 0 帧全透明，其余按 0 → 0.30 → 0.75 → 1.00 → 0.79 → 0.34 的钟形 alpha 淡入淡出。

## 4. 运行时包

| 文件 | 字节 | 内容 |
|---|---|---|
| `runtime/rain.lwfa` | 1,359,184 | 6 条记录，见下 |
| `runtime/courtyard-rain-day.lwr` | 1,228,816 | `LWSR0001` + 小端 RGB565 |
| `runtime/courtyard-rain-night.lwr` | 1,228,816 | 同上 |

`rain.lwfa` 记录：

| key | 帧 | 尺寸 | 锚点 | frame_ms | 场景位置 | 字节 |
|---|---|---|---|---|---|---|
| `boy.rainD` | 8 | 114×115 | (0,0) | 167 | (420,140) | 314,640 |
| `girl.rainD` | 8 | 106×112 | (0,0) | 167 | (542,146) | 284,928 |
| `couple.rainD` | 6 | 148×30 | (74,15) | 650 | (459,263) | 79,920 |
| `boy.rainN` | 8 | 114×115 | (0,0) | 167 | (420,140) | 314,640 |
| `girl.rainN` | 8 | 106×112 | (0,0) | 167 | (542,146) | 284,928 |
| `couple.rainN` | 6 | 148×30 | (74,15) | 650 | (459,263) | 79,920 |

> 头部片段的裁剪框是**显式指定**的（`--crop`），不是量出来的并集框：
> 两个头部裁剪框在场景 x 420..534 与 542..648，**互不重叠**，伞柄（x 533..542）留在中间。
> 用并集框会互相遮挡对方的头。

## 5. 复现

```bash
PY="$HOME/.codex/venvs/meowa/bin/python"
D=assets-src/courtyard-rain-2026-12-07

# 头部眨眼 → 固定锚点片段
"$PY" tools/ambient_clip_pack.py <rain-day-boy.webp> \
  --origin 384,106 --key boy.rainD --out ./out --frames 8 --crop 36,34,150,149 --feather 4

# 呼吸条（复用现有 alpha，只换颜色）
"$PY" tools/couple_breath_strip.py --backdrop "$D/backdrops/courtyard-rain-day.png" \
  --key couple.rainD --out ./out

# 合并成一个包
"$PY" tools/merge_lwfa.py ./out/boy.rainD.lwfa ./out/girl.rainD.lwfa ./out/couple.rainD.lwfa \
  ./out/boy.rainN.lwfa ./out/girl.rainN.lwfa ./out/couple.rainN.lwfa --out ./out/rain.lwfa
```

## 6. 固件接入（**尚未做**）

现有 `lw_v51_courtyard.c` 只认 `courtyard-day.lwr` / `courtyard-night.lwr`，
并且**无条件**绘制 `boy.*` / `girl.*` / `couple.*` 片段。接入雨景需要：

1. 加载第三、第四张底图，并按天气选择。
2. 头部与呼吸片段按天气切换到 `*.rainD` / `*.rainN`。
3. 位置改为上表的场景坐标（现有代码写死 `(420,145)` / `(532,150)` / `(533,278)`，
   新片段锚点为 (0,0)，所以传入坐标要改成 (420,140) / (542,146) / (459,263)）。

## 7. 还没做的

- **雨天环境动画**：账户里已有 6 段（昼雨 `job_20b08fc9` 水坑 / `job_9d78b814` 花盆 /
  `job_2c274ab9` 藤蔓；夜雨 `job_d4683e1f` / `job_0e0e46f3` / `job_fdc8aa25`），
  定位已量出，但**体积过大**（藤蔓 179×387 × 12 帧 ≈ 2.4 MB/段），需要先决定降帧或改用
  代码绘制雨线，**暂未打包**。
- 庭院包 `courtyard.lwfa` 只剩 151,676 B，雨景包必须独立加载（已在 `runtime/` 单独提供）。
