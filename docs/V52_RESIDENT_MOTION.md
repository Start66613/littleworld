# V5.2 客厅住户活动：路径原型及美术接入边界

当前提供的是 **可运行的路径原型，不是客厅已上线的双人走路功能**。接入所需素材不齐时应保留原来的沙发、呼吸、眨眼、季节换装和光照，不让坐姿图滑动或凭空消失。

## 已验证的路线

以 1024×600 客厅画面左上角为原点，位置代表角色双脚底部中心，不是整张图片的左上角：

- 男角色从沙发左座 (455, 367) 起身，到 (455, 418) 再沿沙发前方走；可在靠窗的地板 (207, 418) 或地毯左侧 (325, 490) 停留。
- 女角色从沙发右座 (575, 367) 起身，到 (575, 418) 再沿右边地板走；可在靠书柜的地板 (804, 418) 或地毯右侧 (692, 480) 停留。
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
  -fsanitize=undefined -o /tmp/lw-resident-motion-test \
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
