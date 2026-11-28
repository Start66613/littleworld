# Little World V5.0 开发进度

## 基线

- 2026-11-28 已 fetch 并核对远端分支。`integration/v4-25-wifi@554efc1` 相对 `test/muse-gift@0ed00ec` 为 0 落后、30 领先，`main` 为 `8af0637`。V5 在独立检出 `D:\LittleWorld-V5-Anniversary` 的 `release/v5-anniversary-edition` 分支上开发。
- 已读 V4.25 构建与验收资料、内容加载和时钟接口。复用固定 LVGL 9.5.0、ESP-IDF 5.5.5 和现有板级配置。原生 Windows 主机基线已成功编译。
- V5 独立启动相框界面。旧桌面、游戏、宠物、手札和角色资源留作历史回归。测试使用明确标注的非私人内容。
