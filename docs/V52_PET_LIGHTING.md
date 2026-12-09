# Little World V5.2：宠物动态照明

庭院右上壁灯、客厅台灯都有屏幕空间位置、深度、作用范围和暖光颜色。根据宠物每一帧的图像法线和相对位置计算漫反射与距离衰减，背向灯的像素不再和向光面一起变亮。只更新需要重绘的角色，不全屏加亮或给宠物添加光晕。

- 庭院猫、狗、史莱姆移动时用逐帧法线，已有姿势不变。雨夜的部分宠物和人物本来就画在背景上，不重复叠加或给它们硬套光。
- 客厅现在有一只在地毯和木地板上来回走的小猫。只异步读取它自己的步行片段和法线，不先读完整庭院包，也不挡现有交互。
- 光照是适合这块屏幕的 2.5D 精灵漫反射，不是 3D 光追。固定家具的阴影仍来自原画。

## 宠物贴地阴影

参考 [Godot 的 2D 点光源投影](https://docs.godotengine.org/en/stable/tutorials/2d/2d_lights_and_shadows.html) 和 [Box2DLights 的软阴影](https://github.com/libgdx/box2dlights)，本项目保留角色法线照明，再单独在地面绘制脚下接触影和背离主光源的柔和投影。站、卧和跳跃有不同的阴影参数；离地时阴影留在地面并减淡。每只宠物只用一小块灰度遮罩，不做整屏阴影图，也不引入第三方渲染器。已有烘焙避雨影不叠加；贴地投影不会动态照到墙或家具上。

## TF 卡资源

`dist/littleworld-v51-sd/littleworld/lighting/` 里的五个可选 `.lwn` 对应公开卡的 `cat.walk / cat.left / dog.walk / dog.left / slime.walk`，共 31 帧。从正式 `courtyard.lwfa` 的对应帧导出，再使用 [Meowa 官方离线法线工具](https://github.com/Meowa-AI/meowa-skills/blob/7687064479bbecea96eb9feaced422d1edae5a55/skills/game-assets/references/local-tools.md#normal-maps-scriptsnormal-mappy) 生成。没有调用云端静态图模型，也没有扣积分。

升级原卡时，把匹配版本的 `lighting/` 放进 `littleworld/`，不要覆盖私人内容。已有公开组包脚本会随 V5.1 基础内容一起复制这五个文件。没有匹配法线的姿势、旧卡或损坏资源会用本地轮廓法线，不影响进入场景。真实 RGB565 和透明度始终来自原帧。

复现示例（需要 NumPy、SciPy 和 Pillow）：

```sh
python3 tools/build_v52_pet_normals.py \
  dist/littleworld-v51-sd/littleworld/courtyard.lwfa build/pet-lighting \
  --meowa-script /path/to/meowa-skills/skills/game-assets/scripts/normal-map.py
```

## 验证

`sprite-lighting-model` 验证近远衰减、从两侧照射时高光交换、颜色、镜像、灯灭与透明度。现有 `live-weather-courtyard` 原生回归也会读取真实法线，并确认两处宠物都在移动、切页后返回正确。硬件帧率及长时内存仍须上板测量。

## 客厅猫窝：进窝与睡眠

Meowa 的两段原始动作分别做成 16 帧，每帧 125 ms。进窝只播一次；结束后从相同睡姿切到呼吸循环。两段分别裁到局部活动区域，逐帧保存 RGB565、透明遮罩与对齐的法线。房间使用同一套灯光重新打亮这些像素，而不是在画面上叠加预烘焙亮斑。离开客厅时停止绘制，猫的睡眠、位置与计时仍继续，不会在庭院额外生成一只。

新资源包是可选的：`littleworld/weather/room-cat-bed-entry.lwbm` 和 `littleworld/weather/room-cat-bed-idle.lwbm`。运行时只异步读取当前/下一帧，用专用小块缓冲重打光，不解码整段或刷新整张背景；无新资源时保留原行为。通过 `tools/build_v52_room_cat_bed.py --help` 可查看从原始动画生成补丁的参数，不需要额外生成法线的积分。

进窝动作的头部会随抬身向上移动，不能用以躯干为中心的椭圆抠图。导出时为每帧保留独立搜索范围，并验证原片中的耳部取样点仍在遮罩内。修正版只替换 `room-cat-bed-entry.lwbm`；睡眠动画及固件格式不变。
