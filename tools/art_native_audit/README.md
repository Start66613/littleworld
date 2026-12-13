# Little World V6 · 可选原生美术验收器

这是单独的开发者目标。默认主机、正式固件和主机原有测试都不引入它。它编译同一套 C/LVGL 游戏代码与真实主机入口，只增加文件读取映射、实验入口限制、镜头巡检和刷新计数。不开启模型服务，不连接开发板。

## 用法

在含 CMake 3.19+、可用 C 编译器的开发者终端，从项目根目录配置。Windows 示例使用 PowerShell；设置 `$lvgl` 为本机原本使用的 LVGL 9.5.0 源目录，`$card` 为获得授权的**本地模拟器副本**，不要使用真实 TF 卡。以绝对规范路径指定每个目录，避免符号链接、联接和相对路径。

```powershell
$hook = (Resolve-Path tools/art_native_audit/include.cmake).Path
cmake -S host -B build-art -G Ninja "-DLVGL_DIR=$lvgl" "-DCMAKE_PROJECT_little_world_host_INCLUDE=$hook" -DCMAKE_BUILD_TYPE=Release
cmake --build build-art --target LittleWorldArtAudit -j 6
$exe = (Resolve-Path build-art/LittleWorldArtAudit.exe).Path
$work = (Resolve-Path .).Path
$env:LW_ART_STAGE = ''
$env:LW_ART_ACTORS = ''
$env:LW_ART_TRACE = ''
& $exe --life-check $card "$work/art-stock-01" 35 1 61212 61 21 0
$env:LW_ART_TRACE = 'perf'
& $exe --life-check $card "$work/art-perf-01" 35 1 61212 61 21 0
$env:LW_ART_TRACE = 'film'
& $exe --life-check $card "$work/art-film-01" 35 1 61212 61 21 0
$env:LW_ART_TRACE = ''
& $exe --life-run $card "$work/art-autonomous-01" 35 12 61212 0 12 6
```

输出目录必须此前不存在，且位于授权素材目录之外。不要把截图、测试日志和模拟存档提交到 Git。上述参数依次为模拟秒数、加速、随机种子、WMO、小时、每秒截图数。固定路线只使用种子、天气与时刻，速度强制为 1；实拍序列取样频率见下文。

- **原版与替换版。** 对同一素材目录先不设 `LW_ART_STAGE`，第二次仅将它设为独立的美术差异目录。目录按游戏内相对路径放置文件。只有已知画面、住户动作、天气与法线类型可替换，未命中时回退原位只读。日志中的 `[art:A/B]` 标明实际打开的替换文件，不代表所有素材都被游戏选中。该工具不改变游戏的能力检测；请替换已有图包，不把新增文件的存在当作功能启用。只在可信的本地素材目录运行，不是通用文件隔离沙箱。
- **独立人物层。** 若场景与角色分目录验收，设 `LW_ART_STAGE` 为场景目录，另将 `LW_ART_ACTORS` 设为仅在本机使用的角色目录。后者只接管 `life/actors.lwa6`、`courtyard.lwfa`，以及 `lighting/{cat,dog}.{left,walk}.lwn` 六项。这六项在角色目录未命中时直接回退原件，不再查找场景目录。两个目录相互独立，不包含输出或原件，不合并、不移动素材。单目录方式仍沿用原规则。
- **普通模式。** 清空 `LW_ART_TRACE`，沿用现有 `--life-check` 或 `--life-run`。仅允许这两个实验入口，不允许通过此工具开启交互窗口。原生程序用全新实验存档，标准运行日志可能含示例书籍节选，勿公开。
- **perf。** 使用真实镜头切换：客厅 → 厨房 → 卧室 → 厨房 → 客厅 → 庭院 → 客厅。首次到达每个房间先预热 800 ms，再以 25 ms 步进测 4 秒模拟时间。计时区间中不写截图，区间结束保存 `hot-*.bmp`。`frames.csv` 是 LVGL 实际发生的刷新，`performance.csv` 记录刷新像素、平均值、实际 p50/p95、进程工作集与应用自报内存；p95 为最近秩。静态房间可以是 0 帧，不能当成停止运行。`switches.csv` 区分程序报告的模拟加载时长、含过渡的模拟时长、主机墙钟时长；共享电脑上的墙钟受 I/O 线程调度影响，建议同种子重复至少三次。
- **film。** 每个空间 40 张 100 ms 间隔帧，每次切换 12 张 50 ms 间隔帧，另存 4 张热场，共 236 张原生 BMP（约 415 MiB）。`poses.csv` 记录镜头与角色原生数值，不收集文本。拍摄引入磁盘开销，此模式的耗时不可作为性能结论。
- **数据边界。** 这里测量的是 Windows 原生软件渲染器和 LVGL 局部刷新，不是开发板 FPS、PSRAM 使用量或真实 TF 读取耗时。应用自报内存不包含所有库和缓冲区。随机种子固定不等于异步 I/O 严格同步，比较帧时同时核对角色状态和时间。

## 只读图包清单

Python 3.10+，只使用标准库。默认仅解析已知美术包的格式头与索引，不递归遍历用户目录，不解码角色图像，不打开私人照片、书籍、配置或存档。可选 `--hash-plates` 额外计算房间与庭院整张底图的 SHA256。

```powershell
python tools/art_native_audit/inventory.py --card $card --out "$work/art-index-01" --hash-plates
```

`--stage PATH` 可加入差异目录，输出 `assets.csv`、`clips.csv` 和 `summary.json`。索引帧统计包括底图、法线和多套天气的重复资源，并非独立动作数。格式校验不等于通过视觉验收。
