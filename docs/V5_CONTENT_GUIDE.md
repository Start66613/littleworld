# Little World V5.1 内容制作

## 首次准备

安装 Node.js 22.18 或更高版本及 Python 3.10 或更高版本。Windows 可双击 [Start-Studio.bat](../studio/Start-Studio.bat) 启动编辑器。第一次设备导出前，在仓库根目录安装转换依赖。

~~~powershell
python -m venv studio/private/.venv
& ./studio/private/.venv/Scripts/python.exe -m pip install -r tools/requirements-v5-content.txt
npm --prefix tools/fonts install
pwsh -File tools/setup_scene_font.ps1
~~~

Studio 自动寻找上述虚拟环境。使用其他 Python 环境时，可在启动 Studio 前将 LW_STUDIO_PYTHON 设为该解释器的完整路径。支持使用 LW_STUDIO_FONT 指定同一版本、同一校验值的霞鹜文楷字体文件。字库安装脚本下载的是仓库已固定使用的开源字体。

其他平台在 studio 目录运行 npm ci、npm run build、npm start。这个本机服务的地址是 [127.0.0.1:4317](http://127.0.0.1:4317)。

## 制作礼物和更新 SD 卡

1. 在「相册」添加 JPEG、PNG 或 WebP 照片。拖动缩略图调整日常轮播顺序。可设置第一张封面，为每张照片填写日期、标题和一段回忆。
2. 在「首次礼物与房间」开启引导，填写欢迎语并按希望的顺序挑选照片。该顺序独立于日常轮播。房间主题、默认亮度、轮播间隔、夜间时段与声音也在这里设置。音乐出厂默认关闭。
3. 填写纪念日和一封长信，按需添加称呼、落款和日期。回忆录条目可关联一张相册照片。「默认提醒」支持普通待办、定时一次和每日重复。普通待办无需填写日期或时间。
4. 保存项目，在「设备导出」选择「导出设备 SD 卡目录」。解压 ZIP，让内容索引位于 SD 卡根目录的 `littleworld/content.lwcx`。若已有同名文件夹，先备份，再更新其中的内容索引、照片目录和字库，使它们属于同一次导出。保留同目录已有的房间背景和角色资源。
5. 换电脑或备份时，下载 `.lwpack` 或 `.lwstudio`。两种文件都可在 Studio 中导入并继续编辑。使用模拟器时，向它传入相同的 `littleworld` 目录。

默认提醒和待办只在设备没有提醒记录时导入。已经在设备上设置过的提醒以设备记录为准。

## 文件、容量与字库

- LWCX 保持 `LWCX0001` 魔数与 schema 1。含 V5.1 字段的内容使用 `content_version=3`。V5.1 固件可读取版本 1、2 和 3，仅使用 V5.0 字段的项目可继续导出版本 2。单封长信正文上限 12,288 UTF-8 字节，全部文字索引上限 32,768 字节。设备包最多容纳 40 张照片、32 张精选照片、32 篇回忆和 16 项提醒或待办。
- LWPH 使用 12 字节头部和小端 RGB565 像素。照片等比缩小到 1024×600 以内，单张最多 1,228,812 字节。
- 22 像素文楷字库先检查固件内已有的字形。需要补字时，生成 content-font.bin，大小上限 512 KiB，字体许可证随它导出。导出会列出所用文楷无法显示的码点，修改对应的表情或生僻字后可重新导出。中文正文无需改 C 源码或重编固件。
- 设备包附带 `littleworld/ime.ttf` 和字体许可证。该字库用于设备上的拼音输入和显示新录入的提醒。旧卡缺少该文件时，拼音候选范围缩小到设备现有字库。提醒标题最多 95 个 UTF-8 字节，约 31 个常用汉字。
- Studio 默认项目位置是 studio/private/projects/。把下载的设备 ZIP、.lwpack、备份和私人截图存放在仓库的 private 目录下，或保存在仓库之外。

## 命令行与公开示例

仓库提供已经转换过的公开示例。运行模拟器或 CI 时可直接使用 `dist/littleworld-v51-sd/littleworld`。以下命令可重新生成样例，需要安装「首次准备」中的 Python 依赖和字库。

~~~powershell
New-Item -ItemType Directory -Force build | Out-Null
python tools/make_v5_sample.py build/v5-1-sample.lwpack --our-home
python tools/package_v5_content.py build/v5-1-sample.lwpack --out build/v5-1-sample/littleworld
python tools/package_v5_content.py build/v5-1-sample.lwpack --zip build/LittleWorld-V51-Sample-SD.zip
~~~

用自己的 .lwpack 路径代替示例包，即可转换自己的项目。命令会要求新输出路径，保留已有文件。公开示例含两张精选照片、一篇回忆、两种待办以及一封测试长信。[示例照片来源](../content/v5-sample/SOURCES.md)
