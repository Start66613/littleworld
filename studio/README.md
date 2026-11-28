# Little World Studio

Little World V5.0 的本机内容编辑器。它保留 V1 的项目、照片排序、自动保存、备份与导入功能。现在的编辑页面包括相册、私人情书、纪念日、默认提醒和设备导出。

Windows 双击 Start-Studio.bat，首次启动时需要 Node.js 22.18 或更高版本。在本窗口保持运行期间，浏览器通过 [本机地址](http://127.0.0.1:4317) 访问 Studio。其他平台在 studio 目录运行 npm ci、npm run build、npm start。

设备导出把 .lwpack 转换成可解压到 SD 卡根目录的 ZIP。准备 Python、图片转换依赖和文楷字库后，即可导出照片、长信、纪念日和默认提醒。[内容制作及导出说明](../docs/V5_CONTENT_GUIDE.md)

Studio 默认在 studio/private/projects/ 保存文件和最近 20 份历史备份。导入和恢复创建独立副本，可在内容包中保留旧版项目的数据。右侧提供网页内容预览。如需确认实际设备排版，请使用 LVGL 模拟器。

运行 npm test 可检查项目、容器、日期和本机服务。完成设备导出依赖准备后运行 npm run build、npm run test:ui 可进行浏览器验收。测试使用公开示例照片和生成的测试文字。
