# 小院素材源文件（2026-12-06）

这里放的是小院这一版的**原始素材**，由 Codex 在 2026-12-06 生成并组装；运行时用的成品在
`dist/littleworld-v51-sd/littleworld/`（`courtyard-day.lwr`、`courtyard-night.lwr`、`courtyard.lwfa`）。

| 目录 / 文件 | 内容 |
|---|---|
| `courtyard-day-master.png` / `courtyard-night-master.png` | 1024×600 原画（未压缩、未调色） |
| `courtyard-couple-master.png`、`courtyard-couple.png` | 长椅上的两人（母版 / 交付版） |
| `creatures-master.png`、`creatures/` | 小狗、橘猫、史莱姆的母版与逐只裁图 |
| `motion-v2/` | meowa 生成的动作帧（`meowa_animation.webp`，含 rise / walk 等变体） |
| `repair/` | 修复取舍后的中间产物 |
| `courtyard.lwfa`、`courtyard-*.lwr` | 打包结果（与 `dist/` 里的成品同源） |
| `courtyard-assets.zip` | 写卡用的整包（TF 卡 `littleworld/` 目录结构） |
| `pack_creatures.py`、`courtyard-packed.json` | 打包脚本与记录 |
| `courtyard-packed-preview.png`、`creature-preview.png` | 打包预览 |

## 从素材到成品

1. 母版 PNG → RGB565 小端 `.lwr`（16 B 头 `LWSR0001` + 像素）；
2. 动作帧 WebP → 逐帧 RGB565 + A8，写进 `.lwfa`（`LWFA0001` + 32 B 记录 + 载荷）；
3. 两份成品拷进 `dist/littleworld-v51-sd/littleworld/`，再同步到 TF 卡。

帧率与验证记录见 `reports/v51/TEST_REPORT.md` 与 `docs/V51_CODEX_TASKS.md`。
