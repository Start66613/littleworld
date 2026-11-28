# Little World V5.0 开发进度

## 基线

- 2026-11-28 已 fetch 并核对远端分支。`integration/v4-25-wifi@554efc1` 相对 `test/muse-gift@0ed00ec` 为 0 落后、30 领先，`main` 为 `8af0637`。V5 在独立检出 `D:\LittleWorld-V5-Anniversary` 的 `release/v5-anniversary-edition` 分支上开发。
- 已读 V4.25 构建与验收资料、内容加载和时钟接口。复用固定 LVGL 9.5.0、ESP-IDF 5.5.5 和现有板级配置。原生 Windows 主机基线已成功编译。
- V5 独立启动相框界面。旧桌面、游戏、宠物、手札和角色资源留作历史回归。测试使用明确标注的非私人内容。

## 实现与验证

- V5 内容接入复用 LWCX 和 LWPH，保留历史内容兼容并扩展长信、补充字库及默认提醒。Studio 从 `agent/littleworld-studio-v1@1779a0d` 选入现有编辑器。
- 新版相框采用暖调分区设计。独立入口从默认固件拆下历史桌面、艺术资源和玩法。底层板级连接、分区及手动时钟引擎沿用原实现。
- 调度使用独立提醒记录和最近两份有效快照。夜间、信纸和全屏页共享调度。加入中文提醒模板与限定汉字键盘。
- 原生 LVGL 完成第一轮及第二轮截图检查，随后添测滑动和自动夜间。进一步修复手势结束后的误点和配置自动夜间后的临时退出状态。
- Windows、真实 Studio 导出、离线设备编译和镜像完整性已验收。板上供电、触摸、背光、SD、扬声器以及长时运行待实板验证。[测试报告](../reports/v5/TEST_REPORT.md)
- 发布分支已推送，Linux 核心 sanitizer 与原生 LVGL 回归通过。[GitHub Actions](https://github.com/Start66613/littleworld/actions/runs/46158720931)
