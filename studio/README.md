# Little World Studio

Little World V5.1「我们的小家」的本机内容编辑器。可以制作首次礼物、相册、回忆录、长信和待办，并设置房间的灯光、照片轮播和声音。支持导入 V5.0 的项目和内容包。

Windows 双击 Start-Studio.bat，首次启动时需要 Node.js 22.18 或更高版本。在本窗口保持运行期间，浏览器通过 [本机地址](http://127.0.0.1:4317) 访问 Studio。其他平台在 studio 目录运行 npm ci、npm run build、npm start。

设备导出把 .lwpack 转换成可解压到 SD 卡根目录的 ZIP。安装 Python、图片转换依赖和文楷字库后即可导出。已有房间和人物素材的 SD 卡可以只更新内容文件。[内容制作及导出说明](../docs/V5_CONTENT_GUIDE.md)

Studio 默认在 studio/private/projects/ 保存文件和最近 20 份历史备份。导入和恢复创建独立副本，可在内容包中保留旧版项目的数据。右侧提供网页内容预览。如需确认实际设备排版，请使用 LVGL 模拟器。

运行 npm test 可检查项目、容器、日期和本机服务。完成设备导出依赖准备后运行 npm run build、npm run test:ui 可进行浏览器验收。测试使用公开示例照片和生成的测试文字。
