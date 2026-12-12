# V5.2 客厅住户活动：路径原型及美术接入边界

当前客厅已接入**由完整素材驱动**的双人运行时。公开卡没有完整素材，故不会在公开卡或现有私有卡上启用双人行走。接入所需素材不齐时应保留原来的沙发、呼吸、眨眼、季节换装和光照，不让坐姿图滑动或凭空消失。

## 已验证的路线

以 1024×600 客厅画面左上角为原点，位置代表角色双脚底部中心，不是整张图片的左上角：

- 男角色从沙发左座 (455, 367) 起身，到 (455, 418) 再沿沙发前方走；可在靠窗的地板 (207, 418) 或地毯左侧 (325, 490) 停留。
- 女角色从沙发右座 (575, 367) 起身，到 (575, 418) 再沿右边地板走；可在靠书柜的地板 (836, 418) 或地毯右侧 (692, 480) 停留。
- 走路、起坐和停留有独立计时；两人路线的 x 范围分开，站位避开边柜、沙发底部、狗窝和默认待办区域。不表示已实现拿书或与宠物交互；目前只是到达这些位置。

## 现有素材与缺口

- `assets/visual-v4-2/runtime/daily-room-day.lwr` 是可用于原型的空客厅底图。16 字节 `LWSR0001` 头之后是 1024×600 的小端 RGB565。
- `assets/visual-v4-2/characters/male.walk_{down,left,right,up}/` 有四方向步态。遵循每个 `REVIEW.json` 的保留帧、顺序和周期，不能直接循环整套源帧。旧男角色步态仅适用于相符常服，不用于冬装。
- 找回女角色的常服八方向步态：公开上游 [DesktopPet `b00a7005`](https://github.com/Start66613/DesktopPet/tree/b00a7005f4889644737092dbc7379e2a9b011315/assets/movement) 中 `walk_*`。每方向 8 帧、每帧 100 ms。上游 idle 首帧与 LittleWorld 的 `original-idle.webp` 解码后逐像素相同；64 张步态帧的透明边界、实色边界和时间与历史 `reports/pixel-duo/qianqian-analysis.json` 一致。旧版私有 TF 编译包不是此处的输入。公开上游常服站姿仍缺适配客厅沙发的起身、坐回及冬装步态；摇手或坐姿不能充当走路帧。
- 可用 `tools/extract_desktoppet_walk.py` 从相同版本的本地 DesktopPet 按 Godot 帧区间与顺序提取，输出脚底锚点、时间表和透明 PNG，命令见下。
- 当前客厅的常服、冬装和双人反应主体是双人合成。即使男角色有完整步态，也不能贸然隐藏双人图：那会把留在沙发上的另一人一起藏掉。也不能从合成图强扣肢体再当发布素材。

## 正式接入契约

1. 在与房间及服装相符的素材集内，两位角色需要能独立绘制的坐姿和头眼层。只给已具备起身、坐回、四方向步态、停留姿势的角色设置 `ready_mask`。如没有可独立绘制的双人坐姿，不设置任何角色的位。正式接入不用另存玩家设置；这个掩码应来自检查实际可用的美术能力。
2. 起身、坐回和步态用同一种脚底锚点。摆在 (x, y) 时按帧减去自己的脚底偏移，而不是每帧把透明边界重新居中。起坐的锚点从 y=367 连续调整到沙发前缘 y=389 或逆向调整。走路匀速约 48 像素/秒，转向沿用步态时钟。动作、图层和照明在实图上验收，不用单张示意图替代。
3. 优先用已验证的驻留素材/预取帧，再向 UI 切换角色图层。缺素材、旧 TF 卡、校验不合格或服装不匹配时，应保留已知的成对画面。若运行中出现读盘短读，必须保护最后一帧并暂停推进未能绘制的动作；不要继续移动不动的帧。
4. `lw_resident_room_motion_init` 在进入房间或更新素材集时调用。仅在场景活跃时传入 `lw_resident_room_motion_tick`，不要把息屏、设置页或设备挂起的间隔算进去；最大单次推进 200 ms，不允许从挂起直接跳至目的地。传 `allow_departure=false` 可以等待角色走回座位，例如准备触发必须两人都坐着的双人反应。尚未到座位时不能播放坐姿双人反应。

## 主机验证（不刷板）

```sh
cc -std=c11 -Wall -Wextra -Wconversion -Werror -pedantic \
  -fsanitize=undefined -I firmware/components/lw_ui/include -o /tmp/lw-resident-motion-test \
  firmware/components/lw_ui/src/lw_v52_resident_motion.c \
  tests/host/test_lw_v52_resident_motion.c
/tmp/lw-resident-motion-test
/tmp/lw-resident-motion-test --csv > /tmp/lw-resident-route.csv
```

CSV 是原型画面的接口：第一列毫秒，后面是两组脚底 x、脚底 y、阶段、目标、朝向、步态累计毫秒。阶段按头文件枚举顺序。测试覆盖两角色时间错开及同时活动、四个目标、足点边界/连续性、不同 tick 切分一致、超长间隔限制和缺少素材时禁用。真机画面、步态贴合、材质裁剪与跨服装效果仍需完整素材后另行验收。

公开常服步态复核（将路径换成同一提交的 DesktopPet 本地副本；不要指向私有 TF 包）：

```sh
python3 tools/extract_desktoppet_walk.py /path/to/DesktopPet /tmp/lw-qianqian-public-walk \
  --verify-report reports/pixel-duo/qianqian-analysis.json \
  --verify-idle assets/visual-v4/characters/qianqian/original-idle.webp
```

## 客厅实装资源（仅适配已验收常服）

应用从 TF 卡 `weather/room-residents-base.lwm` 加载一套完整常服，只有成对素材全部可用、场景已就绪、全动效且未显示任何季节装时才显示。雨雪和加载中的场景、缺素材/坏头/短读均保留正式成对座姿。两位角色不会在设置、场景离开或熄屏时跨秒跳步。跨客厅/庭院保存当前会话的离座路程，庭院仍使用现有独立角色图层；还未做跨门走路或书本道具。伸手、站读、坐读和上架尚未发布。

二进制格式：

- 8 字节：ASCII `LWM1`，2 个角色，9 个片段，两个保留零字节。
- 18 个 8 字节片段条目，先男后女：宽、高、脚底锚点 x/y、帧数、16 位小端帧间隔（ms）、保留零字节。片段顺序：坐姿、起身、坐回、下/左/右/上走、正面站立、背面站立。起身与坐回各至少三帧，总时长分别为 560 与 520ms；每方向步态至少四帧。宽为偶数，范围 2–160；高 1–192。
- 数据按条目顺序逐帧拼接，每帧小端 RGB565 像素后紧跟 A8 平面。每帧必须有非空且不全透明的主体。运行时整组预取验收，数据总量上限 2500 KiB（共享缓存还要留给场景和天气）。加载时不产生人物跳跃。
- 单个正面服装步态可先验收或用于单向原型，不应填进背向或侧向，也不能据此把新服装改成 `base`。待同服装所有正式片段齐备，再新增按已核对服装 ID 选择的完整包；当前文件名只接受与常服一致的锚点和剪影。

### Optional resident action provider

A provider may enable each role explicitly and call lw_v51_room_decision_begin on the UI thread, then submit the matching role, request ID and allowed action with lw_v51_room_decision_accept. Ask only while seated; one request per seated episode, 2.4 seconds to accept, and no scheduler wait. The deterministic local choice remains the fallback. Leaving the scene, pausing, opening the dock or changing the visible weather or lighting invalidates offers. The room never accepts coordinates, commands, dialogue, or model credentials. No provider or network transport is bundled. Observe Books approaches the shelf and can start standing reading when the independently validated book sidecar is ready.

## Optional bookshelf: standing pickup, read, replace

With the real room pack loaded, actor 1 may reach (836,418) and play the
authored pickup, standing reading and replacement. A tap on the independent
shelf prop picks that destination at the next scheduled departure without
skipping the walk. The other resident keeps moving. Opening the dock,
pausing, or changing the visible scene/weather/lighting aborts the cycle.
Only fully replacing the book emits a completion event.

The `weather/room-resident-book.lwb` sidecar starts with ASCII `LWB1`,
the byte 4 and three zero bytes. Four LWM1-style 8-byte headers describe
a tight static shelf book (screen anchor 923,357), pickup, standing reading,
and replace (all actor clips share foot anchor 836,418). The shelf prop is
one frame; each actor sequence 4-16 frames at 65-300ms. RGB565+A8 as in
LWM1. Both formats support even widths 2-160 and heights 1-240. LWB1
is capped at 800 KiB; the LWM1 2500 KiB cap remains. Native full-scale
walk/transition assets above that cap need lossless streaming, not a
silent scale change. Simulator fixtures are never production art.
