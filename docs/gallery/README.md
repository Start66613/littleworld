# V5.1 README 画廊

庭院 PNG 是 main 在 `85a7e37` 时已有公开 SD 资源的可浏览副本：

| 预览 | 原始文件 | 源 blob SHA |
| --- | --- | --- |
| courtyard-day.png | [courtyard-day.lwr](../../dist/littleworld-v51-sd/littleworld/courtyard-day.lwr) | `5cf0c5623a46c03b2b4d88e8c372ab3abb6dff18` |
| courtyard-night.png | [courtyard-night.lwr](../../dist/littleworld-v51-sd/littleworld/courtyard-night.lwr) | `f40e44adcff95251547743369da2b38a5c6c9f48` |

LWSR0001 文件包含 16 字节头及 1024×600 小端 RGB565 像素。转换时读取原始 RGB565 像素，按 5/6 位颜色扩展到 8 位 RGB，保存为无损 PNG；不重新生成、缩放、改变构图或添加角色。PNG 仅供 GitHub 浏览，不属于固件或 SD 卡的运行输入。静态背景不包含运行时动态层，不可当成实际运行截图。

其余 README 图片直接链接已有公开截图或已有动作素材，不复制原文件。V5.1 客厅为原生 LVGL 截图；V5.0 相册、长信为注明版本的历史运行截图。
