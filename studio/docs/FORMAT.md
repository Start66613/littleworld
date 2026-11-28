# Studio 容器兼容说明

V5 Studio 继续读写 littleworld-content/1 容器。manifest.json、anniversary.json、letters.json、album.json、resources.json 及媒体路径沿用 V1 格式。旧项目中的 memories.json 与 story.json 可继续往返存储，V5 设备导出只读取纪念日、情书、相册和默认提醒。

- letters.json 的对象可增加 greeting 与 signature。旧包的 subtitle 可作为称呼。
- reminders.json 是可选的 UTF-8 JSON 数组。每项包含 id、title、date、time、repeat，repeat 支持 once 和 daily。
- 设备导出只接受一个纪念日和一封信，可在 Studio 中打开旧项目后删去多余条目，再生成设备目录。
- .lwpack 与 .lwstudio 使用相同容器。设备 ZIP 则包含 littleworld/content.lwcx、按需生成的 photos/*.lwph 和文楷字库。

设备容量、导出与安装见 [内容制作及导出说明](../../docs/V5_CONTENT_GUIDE.md)。
