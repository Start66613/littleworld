# V5.1 美术资源恢复清单

## 房间和双人动作

本轮沿用仓库已发行的 Meowa 房间与双人动作。Windows 模拟器可直接从旧版公开 SD 目录读取。设备优先读取当前 SD 卡的 littleworld 目录；可将下列四件公开运行文件直接与新版内容包的 content.lwcx 放在一起。

- **白天房间** · 历史 `agent/visual-v4-2-polish`（`42a65dd`）的 `assets/visual-v4-2/runtime/daily-room-day.lwr`。1024×600 RGB565，用于清晨和白天的完整场景。与 `dist/littleworld-v4-sd/littleworld` 里的发行件逐字节一致，同时嵌入 V5.1 固件作为无卡默认。
- **落日房间** · 同一房间历史线的 `assets/visual-v4-2/runtime/daily-room.lwr`。保留暖色窗景与点亮的台灯。公开样例 SD 文件已和历史文件逐字节核对。
- **夜晚房间** · 同一房间历史线的 `assets/visual-v4-2/runtime/daily-room-night.lwr`。保留夜景、月亮和台灯。公开样例 SD 文件已和历史文件逐字节核对。设备缺少落日或夜晚专用底图时，沿用白天房间并施加相应色调。
- **双人坐姿、共同挥手、共同休息** · 历史 `agent/visual-v4-2-polish` 的 V4.3 交付 `6c0a461`，运行文件 `assets/visual-v4-3/runtime/daily.lwp`。公开样例 SD 内的同名文件逐字节一致，包含 320×320 透明帧，坐姿 16 帧、挥手 16 帧、休息 1 帧。室内使用原生 1× 比例，资源锚点 (160, 274) 放在沙发的 (516, 368)。V4.2 的 `assets/visual-v4-2/runtime/polish.lwp` 可作为同一 SD 目录的旧版兼容包，含同名角色动作。脱卡时使用从公开 `daily.lwp` 逐字节提取的第一张坐姿，画面仍保留沙发上的两人。
- **房间家具与装饰** · 窗、沙发、两幅墙画、茶几、台灯、书架均是上述原始底图。墙画内可嵌入内容包照片的 87×75 局部缩略图。茶几信封沿用历史界面原生矢量装饰的做法，由 LVGL 线条绘制。首启拆信和长信分别沿用纸色与 V5.0 长信版式。
- **独立人物剪辑** · `agent/visual-v4-meowa-motion` 的 `assets/visual-v4-2/runtime/male.lwp` 和 `assets/visual-v4/runtime/qianqian-wave.lwp` 是既有公开素材。V5.1 固定在沙发上活动，用同一个已校准的双人剪辑保持站位。V4 的独立眨眼、行走和单人挥手留在历史资源包中。

## 私人角色替换

已有 Meowa `handoff/PIXEL_MANIFEST.json`（batch 2）和 `handoff/ASSET_MANIFEST.json`（batch 1）描述完整原版女方、男方母版、原始房间及变体。历史交接记载的完整 `qianqian-base.lwp` 未纳入仓库发行件。它是独立人物包；要替换沙发上的双人，需采用双方授权的联合帧，并复用上述 `daily.lwp` 契约。

将私人双人包放在 SD 卡 `littleworld/daily.lwp`。采用 LWPX、RGB565+A8、320×320 原生画布、共同锚点 (160, 274)，`couple.seated` 为基本动作，`couple.wave` 和 `couple.rest` 为可选动作。可同目录替换对应房间文件，房间采用 LWSR0001，16 字节头与 1024×600 小端 RGB565。优先加载 SD 的同名文件。私人制作包、参考和含私人图片的截图保留于本地。

沙发点按按挥手、相视一笑、轻碰拳、靠肩的顺序播放已加载的动作。可选片段名分别为 `couple.wave`、`couple.look`、`couple.fistbump`、`couple.lean`。新的动作片段与坐姿共用锚点，以一次性播放方式保存。

## 玻璃时钟

三个版本共用一个 510×133 局部图层与 Noto Sans SC 的 164px 数字遮罩。A级雾面采样四个邻像素，B级根据笔画边缘位移取样并调节高光，C级采用柔和半透明底色。最终默认 B，能在白天与夜晚保持轮廓并透出房间颜色。只在分钟、场景或预览样式变更时刷新时钟图层。遮罩以 4 位覆盖率保存，工作图层为 RGB565A8，203,490 字节。Noto Sans SC 字体许可随组件保存。

## 开发来源与运行文件

公开回退坐姿的 SHA-256 为 `3f9e7091523cb55f3d9e09879796437f71f2b9fab198dc745d2ac7907f11e7c4`，可用 `tools/gen_v51_glass_assets.py` 验证并重建。原始背景校验值见 `assets/visual-v4-3/MANIFEST.json`。资源读取和图层缓存沿用 LWSR、LWPX、`lw_pack`、`lw_assets`、`lw_sprite` 和工作线程的逐帧读缓存。本轮重新排布的是原生界面和家具热区，公开底图与动作帧字节未变。

