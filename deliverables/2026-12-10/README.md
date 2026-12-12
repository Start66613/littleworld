# Little World — 2026-12-10 开发交付

这是供复核与合并准备的候选快照，不是发布固件。只在交付分支增补此目录；没有覆盖仓库已有源码或改动主分支。

- [角色成长与 TF 存储候选](candidates/littleworld-tf-deepseek-growth-candidate.tar.gz)：“TF 为持久来源、网关只作临时推理”的候选源码与验证说明。此前在模拟器复验读页和存储；实体卡断电、板上运行及全天行为未验证。
- [庭院自主活动与光影候选](candidates/little-world-yard-prototype.tar.gz)：模型选择、步态渲染、室内/庭院阴影、测试和设计说明。庭院自主活动仍是原型；不要把它当成产品入口已经接通。
- 厨房原始尺寸概念稿：[日景](concepts/kitchen-day.png) · [暮景](concepts/kitchen-dusk.png) · [夜景](concepts/kitchen-night.png)。[卧室与关闭的浴室门](concepts/bedroom-bathroom-door.png)。概念图不是可直接替换的板端资源，也不表示这些房间已接入。
- 未提供固件、API 密钥、本地密钥配置、私人聊天、私人书籍内容、私人角色参考或运行存档。

两个源码包含共享修改。合并时先与实际开发分支做差异核对，**不要**整包依次覆盖，也不要把文件复制到存档目录即视为固件更新。

| 校验对象 | SHA-256 |
|---|---|
| 角色成长候选 | `2058f7449f8221bd31c5c77f39c379827e90e335df44c520d487f4e7524e6852` |
| 庭院候选 | `9a0b4339fbcadcd371293fc0ae1b6382c07f0b04c37b26e1f3ec56bbb5744b72` |
