# 茶花小屋 · 场景像素层 07

只在电脑上合成独立的审阅副本。不是卡镜像，不可把整个目录复制到 TF。以 `cbd2de3ccc009bdea6ffb3c06df486e7ba06bd86` 的资源读取契约为准，固定 1024×600、16 字节头、RGB565 小端、1:1 像素。Python 3.10+，依赖 Pillow、NumPy。

```sh
# 输入必须是已有的本地「美术副本」；输出目录必须不存在且位于输入之外。
python -B tools/scene_atelier/stage.py ART_SOURCE NEW_OVERLAY
python -B tools/scene_atelier/verify.py ART_SOURCE NEW_OVERLAY
```

- **客厅**：抱枕的茶花、针脚和叶片沿用到毛毯、地毯、花壶；边桌是一封压着书签的信，书脊烫金疏密不同。保留中央视线和活动区域。
- **庭院**：拱顶藤蔓、小花与同一花种的木栅挂环；石缝草、落瓣与陶盆釉。雨天挂环压低亮边。只改实际落笔的像素，新笔触从底图局部取环境色，不给整张底图套滤镜。
- 仅匹配 reviewed.json 的已核对底图及 wet-layout.bin。现有位置、窗扇、坐姿、窝、壁灯与主要动画范围逐像素回归。未重制原始法线，未改变贴图尺寸、采样坐标和运行时分配。单个同名资源替换 0 字节增量；scene-art.json 仅作审阅清单。
- 雨/雷雨四张需与同一生成批次的 40 字节 wet-layout.bin 一起测试，保留原宠物布局位。不是把资源直接替换进正式介质：正式构建还需重建完整资产清单。删除审阅副本即可回退，源文件无改动。
- 07 范围是 21 张公共兼容底图、2 张 V6 原生空椅底图和 3 张 LRM1 原生厨房图。仅在本地用已核对的原始空椅图生成；原始图不进补丁。雪景和卧室不在此批。厨房桌面竹编垫、茶花桌旗、烤箱巾和冰箱便笺在同一昼/昏/夜坐标；桌旗按遮挡蒙版收边到 489 行以内，餐具不烘进底图。LRM1 每次重算载荷 CRC。两个内置校验的休息椅复合版也刻意不动。未知 SHA、错误长度、旧输出目录、索引不一致均中止。

### 公开资源回放

公开 V5.2 兼容夹具缺三张基础客厅图时，为前两条命令加 `--public-fallback dist/littleworld-v4-sd/littleworld`。仅当确为已核验的 104 项公开资源夹具时，下面的工具才会组合一份离线可运行的演示副本：

```sh
python -B tools/scene_atelier/public_demo.py tools PUBLIC_FIXTURE NEW_OVERLAY NEW_DEMO
python -B tools/package_v52_weather.py --verify NEW_DEMO
python -B tests/verify_home_fixture.py HOST_EXE NEW_DEMO OUT_HOME
HOST_EXE --weather-test NEW_DEMO OUT_WEATHER
```

公开测试相框紫色色块是无私人照片的测试占位，不是交付场景的一部分；两侧抓图均为 LVGL 宿主真实帧，BMP 无损转 PNG。角色有动画，个别非同相帧不能当成底图差分。此回放只说明公开兼容路径；原生 V6 另用本地 --life-check 佐证，不可替代板上验收。
