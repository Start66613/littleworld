# Little World V5 内容制作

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

## 把内容放进相框

1. 在 Studio 的「相册」选择照片。拖动缩略图调整轮播顺序，需要指定首张时选「设为封面」。可用 JPEG、PNG 或 WebP。
2. 填写纪念日和一封私人情书。信件可以添加称呼、落款和日期。需要桌面提醒时，在「默认提醒」加上标题、日期、时间及是否每天重复。
3. 保存项目，在「设备导出」选择「导出设备 SD 卡目录」。转换会用原图的 EXIF 方向修正照片，并检查信件、照片标题及提醒的中文字符。照片的原始文件保留在电脑上的 Studio 项目中。
4. 解压 ZIP，把其中的 littleworld 文件夹复制到 SD 卡根目录。安装后设备的路径应为 /sdcard/littleworld/content.lwcx。已有同名目录时先备份，再替换内容，避免多套照片与字库混用。
5. 需要留底或换电脑时，再下载 .lwpack 或 .lwstudio。两种文件都可用 Studio 导入并继续编辑。

默认提醒只在设备还没有提醒记录时导入。设备上随后编辑过的提醒以设备记录为准。使用模拟器时，选择和设备相同的 littleworld 目录作为资源根目录。

## 文件、容量与字库

- LWCX 保持 LWCX0001 魔数与 schema 1。V5 写入 content_version=2，设备仍接受版本 1。版本 2 的单封正文上限为 12,288 UTF-8 字节，可容纳超过 3,000 个常用汉字。全部文字索引仍限 32,768 字节。旧版回忆、对话及版本 1 的信件保留原长度限制。
- LWPH 使用 12 字节头部和小端 RGB565 像素。照片等比缩小到 1024×600 以内，单张最多 1,228,812 字节。
- 22 像素文楷字库先检查固件内已有的字形。需要补字时，生成 content-font.bin，大小上限 512 KiB，字体许可证随它导出。导出会列出所用文楷无法显示的码点，修改对应的表情或生僻字后可重新导出。中文正文无需改 C 源码或重编固件。
- Studio 默认项目位置是 studio/private/projects/。把下载的设备 ZIP、.lwpack、备份和私人截图存放在仓库的 private 目录下，或保存在仓库之外。

## 命令行与公开示例

~~~powershell
New-Item -ItemType Directory -Force build | Out-Null
python tools/make_v5_sample.py build/v5-sample.lwpack
python tools/package_v5_content.py build/v5-sample.lwpack --out build/v5-sample/littleworld
python tools/package_v5_content.py build/v5-sample.lwpack --zip build/LittleWorld-V5-Sample-SD.zip
~~~

用自己的 .lwpack 路径代替示例包，即可转换自己的项目。命令会要求新输出路径，保留已有文件。公开示例含两张已注明来源的照片和一封有尾部验收标记的测试长信。[示例照片来源](../content/v5-sample/SOURCES.md)
