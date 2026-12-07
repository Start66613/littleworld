# V5.1 小院改动 · 交接给 Codex

日期：2026-12-06
作者：接手 Codex 的 agent（这一轮负责小院与输入法）
仓库：`D:\LittleWorld-V5-Anniversary`
分支：`release/v5-1-our-little-home`
HEAD：`82477a1`（已推送，远端同步）

---

## 1. 一句话结论

小院从「一张静止画」改成了有环境呼吸、会走动的宠物、会呼吸的两人，代码与素材都已在仓库和 TF 卡上。
**但用户实测后判定「做得太烂」**，我接受这个判断；下面第 5 节是我自己列的可疑点，第 6 节是三种回滚方式。

---

## 2. 当前状态

| 项目 | 状态 |
|---|---|
| 分支 | `release/v5-1-our-little-home`，HEAD `82477a1`，已推送 |
| 板子 | 已烧 `build/p4-v51-wifi/little_world.bin`（4,815,392 B，`0x497a20`，23% 余量），Hash 校验通过 |
| TF 卡 | `F:\littleworld\` 已写入新的 `courtyard.lwfa`（1,303,280 B）与两张 `.lwr`，逐字节 SHA256 校验一致 |
| 卡上备份 | `F:\littleworld\courtyard-before-20261206\`（写入前的三份原件） |
| 宿主测试 | `--home-test` **101 checks / 0 failures** |
| 生成素材 | 全在 `build/courtyard-gen/`（**未进 git**，见第 7 节） |

## 3. 这两轮改了什么

### `e17fd5c` 院子活起来
- `firmware/components/lw_ui/src/lw_v51_courtyard.c`：新增 `pet_t s_pets[ACTORS]` 状态机、`k_ground/k_seat/k_sill` 三类落点、`pet_choose/pet_walk/pet_hop/pet_settle`、`pet_mirror()`（负 `scale_x` 镜像）、`animate_wander()`；原先「46/64 秒一次的 308×144 横穿」巨龙改成天空口袋里的 18 s 慢速滑翔（0.62 缩放 + 地面淡影），并加 3 颗花粉（夜间变萤火虫）与壁灯呼吸光晕。

### `82477a1` 走路循环 / 呼吸 / 擦掉画里的宠物
- 素材：`tools/courtyard_walk_pack.py` 把 cat 8 帧 71×72、dog 8 帧 110×80、slime 8 帧 56×41、couple 4 帧 270×200 写进 `courtyard.lwfa`（179,124 → 1,303,280 B），其它记录原样保留。
- `tools/couple_breath.py`：从背景裁出两人方块，按 `LIFT=(0,1,2,1)`、`CHEST`、`FEATHER` 做垂直 ramp 上移，生成 4 帧呼吸；补丁整块贴回原位，像素与背景一致，所以不留缝。
- `tools/courtyard_clean_backdrop.py`：**画里本来就有三只宠物**，它们走开会留下「幽灵」，用邻近干净地砖覆盖（狗/猫从上方借砖，史莱姆从右侧借砖，因为正上方是长椅腿）。
- `host/v5_host_test.c`：新增小院检查（进入、切昼夜、点宠物、点木门看龙、返回），这也是 101 项里多出来的那部分。

### 更早的 V5.1 工作（同样在这个分支）
`970f79f` 页面分隔线 + 返回按钮入场；`908a11a` 中文输入法（LVGL `lv_ime_pinyin` + 自建 400 音节 / 2,230 字词库）；`58a7061` 打字字体改放 TF 卡（`ime.ttf` 1,009,212 B，固件回到 4.80 MB）。

## 4. 真机实测（烧录后连读四个 10 s 窗口）

```
rendered=516 full=11  px/frame=21643  avg=6032us  p95<=16667us max=24900us over25ms=0
rendered=514 full=60  px/frame=85562  avg=11414us p95<=27868us max=27868us over25ms=55
rendered=304 full=147 px/frame=303198 avg=15648us p95<=25155us max=25155us over25ms=20
rendered=407 full=106 px/frame=167098 avg=11345us p95<=25102us max=25102us over25ms=27
```

对照改动前（同一台机器、同样命令）：`rendered=399 px/frame=12922 avg=2032us max=6945us over25ms=0`。
**结论：帧率没掉（40–51 fps），但每帧脏区从 1.3 万 px 涨到 8.5 万–30 万 px，出现了每窗口 20–55 帧超过 25 ms 的卡顿。** 这是我知道的、可量化的退步。

## 5. 我判断「烂」的可能原因（按可能性排序，供接手者直接查）

1. **精灵与背景画风不是一套**：小动物精灵是 `meowa-animation-run` 从原画生成的像素风 8 帧，边缘比背景手绘硬，站在一起像贴纸。这是最可能让画面「一眼假」的原因。
2. **间距/位置不像画好的场景**：漫游是随机落点（58% 地面 / 28% 长椅 / 14% 窗台），宠物可能站在长椅腿上、窗台边缘或花盆里，穿模和悬空都会出现；我没有做碰撞或遮挡处理。
3. **两人呼吸带可能抖**：呼吸是把上身按垂直 ramp 上移 1–2 px，胸前/肩线附近的像素会轻微游动，凑近看可能像画面在抖。
4. **巨龙剪影太模糊**：我把 4 帧统一压成单色 + 0.62 缩放，远看像一团灰影，近看认不出是龙。
5. **加载开销**：`courtyard.lwfa` 1.3 MB 从卡读取（约 0.7 s），第一次进小院会有停顿。
6. **猫找不到**：漫游逻辑没有保证宠物停在可见区域，测试里也没有断言它的落点。

## 6. 回滚

### A. 只回退小院（保留其它 V5.1 工作）
```powershell
cd D:\LittleWorld-V5-Anniversary
git revert --no-edit 82477a1 e17fd5c
# 卡上素材同时回滚：
Copy-Item F:\littleworld\courtyard-before-20261206\* F:\littleworld\ -Force
```
注意：`e17fd5c` 之前的 `5cadaed` 是 Codex 的提交，回退这两个不会动到它。

### B. 回到 Codex 交付点（丢弃我这一轮全部改动）
```powershell
git reset --hard 5a4acfb
git push --force-with-lease origin release/v5-1-our-little-home
Copy-Item F:\littleworld\courtyard-before-20261206\* F:\littleworld\ -Force
```
（`5a4acfb` 是 Codex 最后一个提交；小院是他做的原始版本。）

### C. 只回退板子
```powershell
cd D:\LittleWorld-V5-Anniversary
git stash list          # 确认没有要保留的
# 用回滚后的源码重新构建并烧录：
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_wifi_firmware.ps1
& 'D:\Espressif\LittleWorld\idf-tools\python_env\idf5.5_py3.12_env\Scripts\python.exe' -m esptool `
  --chip esp32p4 -p COM5 -b 460800 --before default_reset --after hard_reset --connect-attempts 3 `
  write_flash --flash_mode dio --flash_size 32MB --flash_freq 80m 0x10000 build\p4-v51-wifi\little_world.bin
```

## 7. 素材与积分

| 项 | 内容 |
|---|---|
| 生成工具 | `D:\LittleWorld-Meowa\tools\meowa-skills\skills\game-assets\meowart_api.py`，密钥在 `D:\LittleWorld-Meowa\.env` 的 `MEOWART_API_KEY`（每条命令内联设置） |
| 花费（估算） | `general-image-run` 5 + `animate-run` 6 帧 30（**作废**）+ `animate-run` 4 帧侧视 30（**只用来做剪影**）+ 三次 `meowa-animation-run` 各约 35 = **约 170 积分** |
| 生成物 | `build/courtyard-gen/anim-{dog,cat,slime}/**/meowa_animation.webp`（8 帧）、`silhouette-frames/`、`breath/`、`actors/`（导出图）——**都不在 git 里** |
| 卡上成品 | `F:\littleworld\courtyard.lwfa`（含 5 条记录）、`courtyard-day.lwr`、`courtyard-night.lwr` |

**正确用法（这次踩过的坑）**：生成宠物动画要用 `meowa-animation-run --style-mode pixel --resolution 480p --animation-mode loop --output-frames 8 --alpha-mode soft`；透明底由服务做（`--remove-bg-method standard` 是默认），`animate-run` 是旧接口，会漂姿态、还会返回灰底。

## 8. 复现与验证

```powershell
cd D:\LittleWorld-V5-Anniversary

# 宿主：构建 + 小院检查 + 截图
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_demo.ps1
.\build\host-v51\LittleWorldAnniversary.exe --home-test 'dist\littleworld-v51-sd\littleworld' build\out

# 真机帧数据（V5 模式没有控制台命令，只有日志行）
powershell -File tools\console_seq.ps1 -Port COM5 -Baud 115200 -Steps 'status|42000'
# 每 10 s 会有一行：lw_display: 10s rendered=... pixels/frame=... avg=...us over25ms=...
```

## 9. 建议接手后的最小正确路径

1. 先只看一张截图：`build/v45-assets/v51-roam/21-courtyard-dragon.png`，判断「贴纸感」是不是主因；如果是，问题在精灵画风与尺寸，不在动画系统。
2. 把宠物落点改成**手工标注的固定点**（长椅右侧地面、花盆前、窗台花箱前），去掉随机与跳跃，先让画面站得住。
3. 呼吸先关掉（`couple` 记录删掉即可，代码会自动跳过），确认两人静止时画面是否干净。
4. 巨龙如果留着难看，直接删掉 `dragon` 记录，代码里 `find_clip()` 返回 NULL 就不画。
5. 以上三步都干净后，再考虑要不要重新生成精灵（这次生成的 8 帧循环本身是干净的，问题在风格与摆位）。

---

需要我继续的部分（比如按上面第 9 节收敛成「干净版」）随时说；如果要完全交给 Codex，直接用第 6 节的 A 或 B 回滚即可。
