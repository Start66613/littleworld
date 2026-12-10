# Little World：AI 角色自主成长系统技术研究

**报告日期：2026-12-10。范围：源码、论文研究和实验设计，不修改产品代码，不执行真机测试。**

> **按项目最新要求修订（2026-12-10）：TF 卡是角色数据唯一存档。** 本文实码审计中提到的网关 SQLite 是旧候选现状，不是采用方案，也不等于已经迁移。研发须以以下决策为准：
>
> - 书籍和新闻、阅读进度、读后感、技能、日记、角色经历、人格版本和回滚历史都在本机 TF 卡。网关无角色数据库、不写正文/提示词日志、不做磁盘缓存；完全不持久化角色档案。设备提交证据及相关短上下文，网关只返回建议，板端验证后再落 TF。只批准当次必要输入；第三方模型留存和许可须独立核对，默认私有素材不上云。
> - TF 的所有者是板端单写者。每角色 A/B 指针快照加版本、递增序号和校验，新的快照经临时文件落盘、重读通过后替换备用槽，旧有效槽不受触碰；冷历史按月在同一张 TF 分段，名录/索引也是 TF 上的可重建视图。坏卡、拔卡、写失败时降级为只读或内存临时观察，不转存网关，不宣称已保存。可选备份需另行授权。
> - 卡是存储，不是算力。掉线、关电脑或推理不可达时，已经在卡里的书、日记和阅历仍可访问，角色仍可按板上有限规则活动；模型生成新判断可能等待推理端恢复，不影响原有存档。实体板是否直接请求远端是另一个部署选择，不以读取 TF 为前提。

## 1. 结论先读

1. **现阶段不装任何大型代理框架。** 开发板裁定可发生、已发生和无法发生的事；TF 卡保存有出处的阅历和人格投影，网关只临时推理；模型只提议行动、问题和反思，不签发事实、不自己改权限。先用 TF 上的分段事件日志和可校验小快照，明确瓶颈后再考虑可重建的本地索引。
2. **成长的最小可验证闭环：实际读过或做过 → 记事实和出处 → 通过复述与新情景检查 → 影响下一次真实决策 → 能在重启、换模型后复现。** 第二天调出记录只证明记住；答对原题不一定证明理解；用合法动作解决没见过的问题，才是更强信号。
3. **开源能借机制，不能拿结果冒充人格。** 核查原指定六个项目及两个超过一万星的附加参考；Letta Code 仅作为指定项目迁移后的源码例外。有些项目仍活跃，有些只适合做研究基线；没有一个实测证明独立意识、几十年后的人格稳定，或可无修改装到 ESP32-P4。
4. **当前缺口最值得先花时间**：公开主线不含本地候选的读页/阅历链路；桌面只能确认角色 B 真读、部分阅历可取回。新闻正文授权、角色读新闻、A 的自主读书、理解迁移、人格版本和实体设备持久化均未达要求。每日两百篇还需足量正文来源，不能靠前言补数。
5. **把实验变成可否决的门槛。** 同一初态、同一模型、不同干预，设无成长、只存原事件、有反思但不影响动作和完整四组；在 1/7/30/100/365 天按动作和回执评分。本报告给设计，不宣称运行了长期试验。

### 核查方法与证据层次

- GitHub：核对默认分支 HEAD、REST Stars、归档状态及最近 push；链接固定到实读代码和测试，不把网站宣传当实现。核对许可证原文、宿主服务和资料许可。
- 论文：区分方法、作者实际做的实验与可外推范围；不把作者的任务效果直接当作板上能力。
- Little World：区分**公开 main**、可核查的**本地候选**、**尚未验证的实体部署**。以源码、测试及已观察行为为依据；本轮未运行全部上游测试，也未修改原生或网关代码。
- 术语：正文见证是设备或模拟器记录某一版某一段真读完；阅历是角色可找回的带来源知识和主观看法；人格投影是当前决策可见的有版本偏好，不是主观意识。

## 2. 开源证据与横向比较

| 能力 | 优先参考 | Little World 的关键取舍 |
|---|---|---|
| 记忆提取、查重、范围 | Hermes、Mem0、Letta | 可保持几年的历史，不等于每次全放给模型；先保存证据，再产生视图 |
| 世界回执、行为调度、反思 | AI Town、Generative Agents | LLM 不能替设备宣布成功；有明确的停留选项、超时和日界线 |
| 技能与反馈 | Voyager、Hermes | 用原生行为和迁移测试，不让任意生成的代码直接成为技能 |
| 时间冲突、版本恢复 | Graphiti、LangGraph | 借有效期和快照父链，不把数据库或大型框架塞进固件 |
| 自主目标与人格演化 | 各项目只提供局部模式 | 自行实现慢速演化、反证、对照实测和回滚；没有真实意识结论 |

### 开源核查：记忆、反思与可版本化角色状态

**核查口径**：2026-12-10 05:48 UTC 左右读取 GitHub 仓库 REST 元数据与默认分支树，对照 release API。代码链接固定到审阅提交，实际阅读了实现和测试断言，不表示运行了上游完整测试；Star 不证明代码质量，push 时间也不等于功能发布日期。

| 项目 | Stars / 维护与版本 | 最适合借鉴 | 不宜推断 |
|---|---|---|---|
| [Hermes Agent](https://github.com/NousResearch/hermes-agent) | 269,753，未归档；最近 push 2026-12-10 05:41 UTC；release v1.0.0，2026-12-08；审阅 cde8280 | 有界记忆投影与历史回查分开、限权后台复盘、技能经验文档 | 技能文档改进不等于虚拟人物自然成长 |
| [Letta](https://github.com/letta-ai/letta) | 25,694，仓库未归档但 Python V1 API 已退役；最近 push 2026-10-18；release 0.16.8，2026-05-14；主分支 8816d3a 已改为迁移入口 | MemGPT 的分层上下文、V1 类型化 block | Star 不可转算给新仓，V1 不可作为活跃后端采用 |
| [Letta Code](https://github.com/letta-ai/letta-code)（指定项目迁移例外） | GitHub 页面约 4.0k Stars，低于 5k；只作为 Letta 现行源核查；审阅 7800ce2（2026-12-10 03:51 UTC） | MemFS、Git diff、受限的复盘快照 | 不能算符合 5k 的独立项目；也不宜直接装上板 |
| [Mem0](https://github.com/mem0ai/mem0) | 70,281，未归档；最近 push 2026-12-09 09:26 UTC；release API 的最新对象是 TS ts-v3.3.1（2026-09-25），**不是 Python 版本号**；审阅 50d6f44 Python OSS | 从事件提取候选、身份范围过滤、去重与混合检索 | LoCoMo 记忆问答提升不是人格或目标成长的因果证据 |

#### Hermes Agent：可控的缓存、事实回查与后台复盘

- **有界短期投影**。[MemoryStore.load_from_disk / add / _write_file](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tools/memory_tool_store.py#L176-L275) 读取工作经验 MEMORY.md 和用户资料 USER.md 两个视图，保序去重、扫描危险内容、冻结会话快照；[load_on_disk_store 与 _gate_or_stage](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tools/memory_tool.py#L39-L100) 默认上限分别 2,200/1,375 字符；磁盘修改不热改已冻结的前缀。[add/patch/remove 实现](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tools/memory_tool_store.py#L399-L497)检查容量、危险模式与冲突；[锁内原子替换与漂移备份](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tools/memory_tool_store.py#L710-L752)保护并发与原文件。实际测试断言：[冻结快照/加载去重](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tests/tools/test_memory_tool.py#L404-L468)和[批写、重复提交与异常批次](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tests/tools/test_memory_tool.py#L529-L609)。
- **先定位再回查**。[session_search_tool._search_rows / _discover](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tools/session_search_tool.py#L548-L632) 用 FTS5 和时间窗做发现，按会话谱系归并；回显、压缩摘要不能当作新的原始证据。[候选水化位置 _hydrate_hit](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tools/session_search_tool.py#L519-L547)。Little World 借两段检索：先返回少量事件 ID 和短标题，再取必要原文。不要把几年日记全部塞进前缀，也别把早前模型自己说过的话等同于发生过的事。
- **限权后台复盘**。[spawn_background_review_thread](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/agent/background_review.py#L1464-L1500)按目标启动复盘；[_review_tool_whitelist](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/agent/background_review.py#L1216-L1263)按触发类型和 profile 授予有限能力；[输入预算求解](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/agent/background_review.py#L280-L327)不是零成本。测试明确验证[仅技能复盘不给记忆写权限](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tests/agent/test_background_review_memory_scope.py#L31-L50)和[线程内能力限制](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/tests/agent/test_background_review_toolset_restriction.py#L88-L147)。[官方记忆文档](https://hermes-agent.nousresearch.com/docs/user-guide/features/memory)及[技能文档](https://hermes-agent.nousresearch.com/docs/user-guide/features/skills)解释程序式经验的编码和复用，不能证明虚拟人长期人格成长，本轮未检得用于证明该效果的官方论文。
- **拒绝照搬点**：以上现行工具入口有审批模块加载失败时仍继续的兼容路径，后台复盘配置读错也可能保持开启。Little World 应在缺少校验器、隐私能力或预算时只留事实、冻结自我修改。扫描模式只能补充，不能证明摘要为真。不运行 Hermes 自动改代码能力；只学“操作结果与失败反馈→提议→外部验证→复用”。

#### Letta：分层记忆与版本化，不是人格更新器

- [主分支迁移声明](https://github.com/letta-ai/letta/blob/8816d3a8516893bfdc0fa14bfb1235226012e295/README.md)明确 V1 退役。历史 0.16.8（1131535）中 [Memory/BasicBlockMemory](https://github.com/letta-ai/letta/blob/1131535716e8a31c9a437f8695e25ac98f203a24/letta/schemas/memory.py#L688-L855)把带标签 block 按模式渲染入上下文，工具修改特定 block。服务端 [BlockManager.update_block_async](https://github.com/letta-ai/letta/blob/1131535716e8a31c9a437f8695e25ac98f203a24/letta/services/block_manager.py#L211-L279) 与 [no-op/update 测试](https://github.com/letta-ai/letta/blob/1131535716e8a31c9a437f8695e25ac98f203a24/tests/test_block_manager_noop_update.py#L36-L123)区分内容更新重建和空更新/元数据操作。
- **现行 MemFS 具体证据**：[getScopedMemoryFilesystemRoot / ensureLocalMemfsCheckout / renderMemoryFilesystemTree](https://github.com/letta-ai/letta-code/blob/7800ce2eca6f8fd64a3502e74d4c6e7917498e3f/src/agent/memory-filesystem.ts#L40-L355)按 agentId 选根，有本地初始化或 checkout 启动路径，内存目录投影限制行/字符/分支。[commitMemoryWrite](https://github.com/letta-ai/letta-code/blob/7800ce2eca6f8fd64a3502e74d4c6e7917498e3f/src/agent/memory-git.ts#L1022-L1066)提交具名路径；[写前保护测试](https://github.com/letta-ai/letta-code/blob/7800ce2eca6f8fd64a3502e74d4c6e7917498e3f/src/agent/memory-git.precommit.test.ts#L66-L170)拒绝修改只读文件或代理更改自己的只读属性；[turn 后同步测试](https://github.com/letta-ai/letta-code/blob/7800ce2eca6f8fd64a3502e74d4c6e7917498e3f/src/agent/memory-post-turn-sync.test.ts#L102-L169)区分主记忆与多个附加仓的失败；[复盘快照函数](https://github.com/letta-ai/letta-code/blob/7800ce2eca6f8fd64a3502e74d4c6e7917498e3f/src/cli/helpers/reflection-memory-v2.ts#L43-L90)只展开预算内的核心投影。[官方 MemFS](https://docs.letta.com/concepts/memfs)和[官方 dreaming](https://docs.letta.com/configuration/memory)说明按步数或上下文压缩触发，且二次代理复核需要额外 Token，也不等于用户审批。
- **论文与采用边界**：[MemGPT §2/§3](https://arxiv.org/html/2310.08560)以主/外部上下文、有界 FIFO 和递归摘要支持长对话及文档任务；[Sleep-time Compute](https://arxiv.org/abs/2504.13171)研究提前计算理解在后续问答上的开销与准确性，不是在验证梦境、人格或真实意识。论文与现行 Letta Code 并非逐行相同。借用“白天写事实，夜间输出变更候选，下日加载小快照，历史有 diff/可回滚”。不要跑 Git 上板，先用网关 SQLite 版本表/父版本/hash 和板端带版本的快照/回放。角色种子与高权限字段应由应用权限保护，不能只靠可编辑的提示或 hook。

#### Mem0：范围与去重；2026 Python 代码不能等同 2025 论文

- [论文 §2.1/2.2 和附录 B](https://arxiv.org/html/2504.19413v1)从近期消息及滚动摘要提取候选事实，取已有相似项，再由模型决定 ADD/UPDATE/DELETE/NOOP。论文图版记录实体、关系和时间，可把旧关系标为作废；作者评测 LoCoMo 问答准确性和资源，不是中文书页、ESP32 或人格演化。
- [当前 Python OSS Memory._add_to_vector_store](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/mem0/memory/main.py#L881-L1100)已是分阶段增量管线：范围内最近 10 条消息及向量近邻 10 条，用一次 LLM 增量抽取，再对已有候选及批次文本做哈希判重、成批嵌入和写入，只给确认存储的条目追加历史；[独立的 update/delete/history](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/mem0/memory/main.py#L1829-L1974)仍存在。不能把论文的四操作逐字归给当前 OSS add，也别把[平台图记忆](https://docs.mem0.ai/platform/features/graph-memory)计作 TF 能力。[现行实体链接](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/mem0/memory/main.py#L1100-L1155)是实体规范化归并与 memory ID 连接，不等于论文全部三元组动态更新。
- [Memory._search_vector_store](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/mem0/memory/main.py#L1642-L1735)范围内扩大语义候选池，再用后端可用的关键词/BM25 与实体加权评分，过滤过期；候选基于语义集合，并不是语义并关键词的完整 union。测试覆盖[评分明细](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/tests/test_memory.py#L212-L245)、[异常模型输出容错](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/tests/test_memory.py#L438-L481)、[CRUD 与变更历史](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/tests/test_memory.py#L50-L93)。[SQLite 历史表](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/mem0/memory/storage.py#L102-L151)是审计启发，不代表跨向量库和 SQLite 已拥有同一事务。
- **本项目应改**：只用角色、书本版本、已经完成的读页事件、页码、原文 hash 形成证据键；摘要、理解、价值倾向不混充事实。新闻保留“世界内已发表的报道、交叉核实、亲历”区别。文本近似只提出候选归并，不覆盖原证据；先 SQLite 事务、角色分区与中文分词/字符 n-gram，向量索引只在网关有明确增益后加，随时可重建。

#### 共同决策与许可证

| 需求 | 已有模式 | 自研并实验验证 |
|---|---|---|
| 持久记忆 | Hermes 有界投影和原始历史定位，Mem0 范围过滤，Letta 分层和提交历史 | 真正事实来源、跨模型/重启/断网同步、长期压力和错误恢复 |
| 反思/睡眠 | 限权后台复盘、compact、二次审阅 | 反思提案不回写原始事件，梦必须另存、不可检索为事实；对收益做成本消融 |
| 人格与目标 | 可编辑的角色资料、操作经验和当前上下文 | 类型化稳定基线与渐变层、新旧观念并存、小步变化、锁定/回滚、独立行为测试；没有真实意识证据 |
| 技能 | 技能文档帮助重复业已实践的流程 | 从游戏成功/失败/迁移任务验证能力，用世界观测颁发，与角色陈述隔离 |
| 可信写入 | 容量限制、原子写、版本提交、门禁与失败可见性 | 角色范围、操作白名单、证据键、空更新幂等；保护证据不让模型删除，提案影子测试 |

[Hermes 根 LICENSE](https://github.com/NousResearch/hermes-agent/blob/cde8280529e03d235ad596b39ca6d9f195b13c65/LICENSE)是 MIT 正文后附第三方 OAuth 凭证与 fork 自用凭证说明；GitHub SPDX NOASSERTION 不等于闭源。[Letta 原仓](https://github.com/letta-ai/letta/blob/8816d3a8516893bfdc0fa14bfb1235226012e295/LICENSE)、[Letta Code](https://github.com/letta-ai/letta-code/blob/7800ce2eca6f8fd64a3502e74d4c6e7917498e3f/LICENSE)和[Mem0](https://github.com/mem0ai/mem0/blob/50d6f4435b39a94fcc410fc25b45e237849d3bc5/LICENSE)根许可为 Apache-2.0，若移植实际代码须审查版权、许可、适用 NOTICE、修改标记、专利/商标边界与第三方依赖；提取思想也保留出处。新闻/小说、凭证和模型权重的许可独立于框架开源，不应把它们自动上传或重新发布。

热度与维护原始入口：[Hermes REST](https://api.github.com/repos/NousResearch/hermes-agent) · [Letta REST](https://api.github.com/repos/letta-ai/letta) · [Mem0 REST](https://api.github.com/repos/mem0ai/mem0) · [Letta Code GitHub](https://github.com/letta-ai/letta-code)。本台获取 Letta Code 精确 REST 数据返回 403，采用官方页面约数，不编数字。

### 上游源码实查：世界行为、反思和技能

热度用 2026-12-10 UTC 当天 GitHub REST stargazers_count，维护用默认分支 HEAD 的提交时间，仓库 pushed_at 单列；三者均未归档。热度不证明生产成熟，重放短期行为不证明独立人格或主观意识。下述链接固定到实读的提交。

| 项目 | Stars、许可证与维护快照 | 可迁移机制 | 不能声称的能力 |
|---|---|---|---|
| [Generative Agents](https://api.github.com/repos/joonspk-research/generative_agents) | 22,471，[Apache-2.0](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/LICENSE)；[HEAD](https://github.com/joonspk-research/generative_agents/commit/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4) 2023-08-11，README 更新；仓库 pushed_at 2024-08-05。机制成熟的研究基线，非活跃生产依赖。 | 受观测约束的记忆流、检索、带引用反思、逐日计划与临时反应 | 多年运行、可回滚人格演化、跨模型迁移、独立事实验证 |
| [AI Town](https://api.github.com/repos/a16z-infra/ai-town) | 10,912，[MIT](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/LICENSE)；[HEAD](https://github.com/a16z-infra/ai-town/commit/9a1bd4c5896a93cba8192b82c887ac1138f60294) 2026-12-08，流式 UTF-8 修复，pushed_at 同日。有近期维护、可部署样板与单测。 | 世界时钟与异步代理解耦、冷却/超时、社交摘要、候选重排、带引用反思 | 普通活动不由 LLM 自主学习选择，未证实阅读改变习惯、人格或长期目标 |
| [Voyager](https://api.github.com/repos/MineDojo/Voyager) | 7,361，[MIT](https://github.com/MineDojo/Voyager/blob/55e45a880755d0c8c66ca7fb5fe7962ac8974f89/LICENSE)；[HEAD](https://github.com/MineDojo/Voyager/commit/55e45a880755d0c8c66ca7fb5fe7962ac8974f89) 2023-07-27，为依赖兼容性修复；pushed_at 2024-04-03。超过 5k，未到 10k。 | 世界状态驱动课程、反馈后改进、成功后登记技能、失败历史 | 自评不等于引擎事实；技能成功不等于价值观变化，不引入动态执行生成代码 |

#### Generative Agents：值得借鉴有出处的反思，不要照搬“改人格”

- [Persona.move](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/reverie/backend_server/persona/persona.py#L185-L227) 串联跨日检测、感知、关联检索、计划、反思和执行；[perceive.py 的 perceive](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/reverie/backend_server/persona/cognitive_modules/perceive.py#L25) 按空间距离和 att_bandwidth 截断，只记 retention 窗口内新出现的主谓宾，复用相同 embedding 文本。窗口去重不等于持久化幂等。LW 应只记录角色视域内的实发事件、已做动作和已读页，不能每帧发送整个世界。
- [associative_memory.py 的 ConceptNode、AssociativeMemory.save/add_thought](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/reverie/backend_server/persona/memory_structures/associative_memory.py#L19) 将 event/thought/chat 分列，记关键词、日期、意义分、embedding 键及证据 filling，保存 nodes/embeddings/kw_strength JSON。存在 expiration 字段不证明已实现遗忘：核阅的全量语义检索没有按它裁剪，save 也不保存最近访问时间。年尺度不宜用全文件重写与全量排序。
- [retrieve.py 的 new_retrieve/extract_recency](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/reverie/backend_server/persona/cognitive_modules/retrieve.py#L132-L262) 将时近、意义、余弦相关性各归一并加权，回写中选访问时间。有一个不可照搬的细节：候选按 last_accessed 升序，小索引用更小衰减指数；若因子小于 1，较旧候选在此分量反而更高。LW 应以实际流逝的世界时间算衰减，明测“同等重要且相关时，新证据得分不低于旧证据”。
- [reflect.py 的 reflection_trigger/generate_insights_and_evidence/run_reflect](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/reverie/backend_server/persona/cognitive_modules/reflect.py#L21-L168) 以累计意义触发，生成主题、检索、得到高阶想法，再把模型引用的序号映回节点 ID。代码在解析异常时可返回占位 thought，add_thought 也会忽略证据深度计算异常；能写引用并不代表推论可靠。LW 派生记忆必须引用真实存在、角色可见、日期与版本一致的底层证据；拒绝占位与循环引用，不让反思覆盖事实。
- [plan.py 的 revise_identity/_long_term_planning](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/reverie/backend_server/persona/cognitive_modules/plan.py#L408-L521) 从旧状态与近期事件改写今天的 currently 和计划文字；代码仍有 TODO 和自赋值，不足以证明系统性人格演化。[同文件 _should_react/_create_react/plan](https://github.com/joonspk-research/generative_agents/blob/fe05a71d3e4ed7d10bf68aa4eda6dd995ec070f4/reverie/backend_server/persona/cognitive_modules/plan.py#L699-L962) 允许随当前社会事件判断是否应答、重排计划；可以借鉴“计划可打断，行为仍由世界验证”。
- [UIST 2023 论文 §§4–8](https://arxiv.org/pdf/2304.03442)：原型 25 个角色，含观察/反思/计划消融、人类对角色访谈结果的可信度评价，以及两天的消息扩散、关系更新和派对参与等描述性测量；论文记录记忆虚构、地点规范误判、成本等失败。不能把短期可信度作长期客观成长。核读了认知代码与论文实验；顶层未见测试入口、递归全仓树响应被截断，因此不声称此项目没有任何测试或本次已运行全套。

#### AI Town：最有价值的是异步运行、回忆输入边界，不是人格自我训练

- [abstractGame.ts 的 runStep/engineInsertInput/applyEngineUpdate](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/engine/abstractGame.ts#L22-L181) 和 [Agent.tick/startOperation](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/aiTown/agent.ts#L49-L254) 将模拟时钟、输入水位线和异步代理操作分离，并有操作 ID、超时、邀约冷却、对话时长及轮数上限。[agentInputs.ts](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/aiTown/agentInputs.ts) 的 finish 分支检查 operationId。普通 [agentDoSomething](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/aiTown/agentOperations.ts#L100-L175) 仍从 ACTIVITIES 随机抽样，源码明示让 LLM 选活动是 TODO。不能用其存在行动循环证明它的行为是记忆驱动的。
- [memory.ts 的 rememberConversation](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/agent/memory.ts#L24-L85) 记录第一人称对话摘要、重要性、向量、conversationId 和参与者；[searchMemories/rankAndTouchMemories](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/agent/memory.ts#L158-L231) 按 playerId 过滤，向量先超取，再按归一相关性、重要性、访问小时指数衰减重排，lastAccess 写回节流（300,000ms），零极差返回 0 避免 NaN。源码 TODO 承认仅从相关向量候选重排会漏掉重要或刚发生的内容。LW 应合并最近、相关书目、高重要性少量候选后再打分，不导入 Convex。
- [同文件 insertReflectionMemories/reflectOnMemories](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/agent/memory.ts#L294-L437) 取最近最多 100 条，反思后累计分 >500 才生成较高层想法，引用映射为 relatedMemoryIds。不是摘要真实性裁决，也没有新旧观念仲裁与人格持久化回滚。
- [conversation.ts 的 relatedMemoriesMessages](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/agent/conversation.ts#L226-L250) 将回忆以显式不可信的 JSON 资料注入，不晋升到系统指令。[conversation.test.ts](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/agent/conversation.test.ts) 三条测试证明消息角色、含指令形状的历史不改变消息结构、无召回时不增消息；不是端到端保证模型从不受资料内容影响。[abstractGame.test.ts](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/convex/engine/abstractGame.test.ts) 覆盖首次编号、接续最新编号及清理旧输入后继续沿游标编号。本次读过断言，未重装 Convex 或跑完整 Jest。项目 [README 运行与资产说明](https://github.com/a16z-infra/ai-town/blob/9a1bd4c5896a93cba8192b82c887ac1138f60294/README.md) 列出不同来源的美术，代码 MIT 不直接授权所有第三方贴图。

#### Voyager：学习结果必须过一个能被检验的成功门槛

- [CurriculumAgent.propose_next_task/update_exploration_progress/clean_up_tasks](https://github.com/MineDojo/Voyager/blob/55e45a880755d0c8c66ca7fb5fe7962ac8974f89/voyager/agents/curriculum.py#L240-L367) 让世界观测、进度、完成与失败历史影响下一任务；首次和背包近满有显式硬规则，常态任务由模型提出并有格式重试。成功去重、失败可计重复，转成功清除旧失败记录，分 JSON 保存。[run_qa](https://github.com/MineDojo/Voyager/blob/55e45a880755d0c8c66ca7fb5fe7962ac8974f89/voyager/agents/curriculum.py#L384-L415) 提拟深入问题、命中近似缓存时复用答案；答案来自模型，绝不是“实际查书”。LW 可反过来只从真的可读目录选资源，让未解问题成为动机、不是已学事实。
- [Voyager.step/learn](https://github.com/MineDojo/Voyager/blob/55e45a880755d0c8c66ca7fb5fe7962ac8974f89/voyager/voyager.py#L203-L355) 执行后把环境事件、错误及批评回馈下一步；超出重试放弃，只有通过 Critic 的任务登记技能。部分放置失败恢复物品，不等于所有世界变化可完整回滚。[CriticAgent.check_task_success/ai_check_task_success](https://github.com/MineDojo/Voyager/blob/55e45a880755d0c8c66ca7fb5fe7962ac8974f89/voyager/agents/critic.py#L91-L137) 自动模式仍由模型评估环境数据，论文记录实做却未被识别等误判。LW 应首选世界引擎谓词：浇水要求目标与水量状态实际变化；读书要求页完成见证；理解要求新问题上表现真实提升。不能拿“我说我会了”当证据。
- [SkillManager.add_new_skill/retrieve_skills](https://github.com/MineDojo/Voyager/blob/55e45a880755d0c8c66ca7fb5fe7962ac8974f89/voyager/agents/skill.py#L53-L132) 生成描述与向量索引，重名写 V2/V3 文件但当前索引覆盖，断点读 JSON 与 Chroma。保留旧文件不等于事务升级与回滚。LW 不把生成代码交游戏执行，只复用验证过的动作原语组合 ID、前后条件、失败历史和有效证据。
- [论文 §§2–4 与附录](https://arxiv.org/pdf/2305.16291) 在 Minecraft 的指定基线与提示预算下报告，160 次提示迭代唯一物品数为对照 3.3 倍、行进距离 2.3 倍，进入木质工具层的提示迭代速度最多 15.3 倍；另检验技能的跨世界任务迁移。论文承认有无效任务、环境反馈误判、成本及小模型限制。它证明可观察技能表现，不证明其它世界、视频游戏之外或长期人格的同等增长。固定提交的完整 Git tree 未见认知单测目录，只见 issue 管理工作流；没有在本次运行 Minecraft 复现实验。

### 选型结论及应自研边界

1. Generative Agents 提供“事实节点 → 引用反思 → 下一次计划”的认知链；将小说情节、教材论点、新闻报道、角色观察、个人感受分别标识。消息在世界里发生与角色亲眼见到不是同一个事实，新闻不来自模型预训练。
2. AI Town 提供“世界不停、异步判断、过期丢弃、行为冷却”的稳定机制；在板端真实状态下列出可选而非每帧调用，兼容等待。好奇、社交、休息、预算和未完成目标是可记录的工程变量，不是主观意识的证据。
3. Voyager 提供可操作的验证标准：接触材料、能生成有依据的理解、陌生情境能用、隔一段时间仍有效。记录反证、失败和后续修正；无独立验证不提升能力。目标长期未达可拆分、暂停或替换，失败不促使无限调用。
4. **人格更新需要 Little World 自研**：不可变身份和安全约束；可变偏好、习惯、暂定观点分别建模；新旧矛盾并列并保留证据，跨天多次独立表现再有限速调整；状态带版本、理由、可回滚。睡眠是可安排的批处理阶段，梦境若做只作假设/未来探索，不能写回为事实。

**本次额外做的无网络微复现（不是上游全量测试）**：提取固定提交中实际 Python 函数 AST，以两个按访问升序的节点调用 Generative Agents 的 extract_recency，设 factor=.99，旧节点 .99、新节点 .9801，直接复现时近项方向；将 Voyager 的 clean_up_tasks 原函数与内存存储桩运行，确认 A/A/B 转成 A/B、已成功 A 从失败剔除而 C/C 保留两次、两组快照各写一次；从 AI Town 源码取 relatedMemoriesMessages，擦除 TypeScript 类型后在 Node 执行，验证空列表不加消息、引号和换行仅作 user 层 JSON 数据。均未调用模型、挂载外部游戏或声称会话端到端安全。

## 3. 当前系统与实码缺口

### Little World 实码审计：先分清远程主线、本地候选与实机

#### 版本、证据和范围

- 远程 `main`：用 `git ls-remote … refs/heads/main` 核对为 [`189078cf9d51845db2060e6aeadc724bc32d1486`](https://github.com/Start66613/littleworld/commit/189078cf9d51845db2060e6aeadc724bc32d1486)，提交时间 2026-12-07 11:27:33 +08，题为 V5.1 展示文档更新。对同 SHA 执行 `git ls-tree` / `git show`，实际存在 [原生界面](https://github.com/Start66613/littleworld/blob/189078cf9d51845db2060e6aeadc724bc32d1486/firmware/components/lw_ui/src/lw_v5.c)、[天气 worker](https://github.com/Start66613/littleworld/blob/189078cf9d51845db2060e6aeadc724bc32d1486/firmware/components/lw_weather/lw_weather.c)、[天气主机测试](https://github.com/Start66613/littleworld/blob/189078cf9d51845db2060e6aeadc724bc32d1486/tests/host/test_lw_weather.c) 和 [32 MB Flash 分区表](https://github.com/Start66613/littleworld/blob/189078cf9d51845db2060e6aeadc724bc32d1486/firmware/partitions.csv)，**没有**以下候选的 `resident_library_growth.py`、`resident_model_bridge.py` 或 `news200` 文件。GitHub 的 README/CI 可以证明当时公开基线，不证明后来本地补丁已推送、烧录、上线。
- 本地候选：以 `df3f926` 公共基底按历次发行源码覆盖重建；关键包括 `LittleWorld_书库日报_源码补丁.zip`、`LittleWorld_128部中文书库_TF合并包.zip`、`LittleWorld_自选书与阅读阅历_本地网关补丁.zip`。阅历补丁 ZIP 已交付，SHA-256 `ee3b518798de3075279bc9b8dea09e1b93f334e1d5db7cbd483d856aae28f55d`。下文未标“GitHub main”的行号均针对该**重建候选**，不是主线永久链接。
- 已有的桌面真模型短测完成：女角色自主选《商君书》，C 模拟器确认读完第 1 对页；经独立真模型复核后存入一条有出处的短思考，模拟下一日可检索，男角色无此记录。短测的正式晚间日记没有通过校验，**独立复核的短感想不是日记**。不使用未完的一小时场次作为成长证据。本次只做源码/行为日志审计，未烧录、未读写实体 TF、未访问用户私有书或聊天内容。

#### 当前真实链路及缺口

| 模块 | 代码中确有的实现 | 还不能声称的能力 |
|---|---|---|
| 设备生活与动作 | `firmware/components/lw_ui/src/lw_v52_resident_brain.h:28–39,131–172,179–219,335–438`：每 lane 8 条、共 5 lanes 的小型事件环，`lw_resident_brain_init/flush` 读取/写入 A/B blob（`lwbrain_a/b`）；`lw_rb_observe`、`lw_rb_pick`、`lw_rb_complete` 和 `lw_resident_brain_tick` 控制观察、回忆及互动状态。实体侧 `lw_v5.c:1690–1744` 只在场景可见时记有效观察。 | 双角色有独立状态和日记槽，并不意味着动作完全对称。此环会覆盖旧事件，未形成带持久语义、可反证和版本快照的多年经验层。固定气质、观察模板、冷却和白名单不等于人格形成或真正动机。 |
| 自主挑书、页证与 TF 进度 | `lw_v5.c:1246–1290,1358–1478` 的 `library_catalog_load/life_shelf_load/life_offer_library/life_apply_library`：挂载经核验的 `books/library-v1.bin` 和各书 TXT+LWT1 侧索引；角色 B 在室内才可收取最多 8 本候选，轮转窗口最多检查 24 条，模型也可保持原地。网关 `tools/resident_library.py:numbered_actions/numbered_reply/validate_reply` 只接受当轮动作/书目，稳定 ID 绑定版本。动作完成不是一句“我读过”：`lw_v5.c:1528,1646–1679,1716–1735` 先打开实际对页，检测预览可见和同日、同一次尝试，再收到取书读完归还事件，调用 `lw_library_note_completed`。 `lw_v52_library_state.h:8–47` 及 `.c:77–93,175–210` 分 A/B、每角 128 条版本进度，`device/resident-library-a.bin/b.bin` 保持两个槽；放回不删已读历史，续读只匹配同一版本。 | 固件的公共目录阅读动作仍明确只有 B（`actor!=1u` 直接拒绝，`lw_v5.c:1371,1720`），A 的存储布局不等于 A 真能读。最多 8 个由设备筛选的书名不是让模型遍览 128 本。动作 lease、页推进与可见完成是可靠的工程读证，不证明角色理解了文本。如今也不是角色可主动任意回翻、快进、挑时间或去任意地点阅读。 |
| 网关与所谓“云端 AI” | `tools/resident_model_bridge.py:604–650,730–821,1052–1124,1144–1225,1258–1350`：优先数字 loopback，可选私网绑定且需随机强 token；显式官方 DeepSeek 模式与本地模式分开，参数对远端书料另作开关。`Provider.call` 和 `Bridge.decide` 对动作、对话、期限/预算校验，本地 schema 将复杂结构缩成受限整数，解码后再校验候选；不可用则否认选书、不硬选。设备 `lw_v52_resident_link.c:105–151,217–247` 只传结构化 ID/shelf/活动，不在提交里附全文。 | 模型可运行在本机网关或经授权的官方远端，不是已经部署的互联网端服务；公开仓库/真机均未验证新的阅历网关。私有聊天与读页素材不应自动跟随普通云端请求。限时会丢弃格式或证据错误的新回答；断网不应使角色假称做过动作。 |
| 正文验证与知识阅历 | `tools/resident_library.py:187–210` 的 `parse_read_witness/read_metadata` 约束角色、动作、日、目录版本和页范围；`tools/resident_library_pages.py:28–115` 用目录 CRC、稳定 ID、书文件 CRC、重算 canonical LWT1 索引以及双次文件状态检测，验证版本只交付当前实际对页，而不送整本。 `tools/resident_library_growth.py:58–86,89–186` 的 SQLite 以 `(actor,book,edition,page,day)` 排重，`record/experience/context` 储源短句、页指纹和可选第一人称感想，本地私有权限；检索先相关书再有反思/新近，仅回少量同角色记录。 `tools/lw_sim_reading_day.py` 的 `--library-growth` 将渲染确认的每个对页交给 `X-LW-Reading-Memory: record`，网关可空闲时做反思。 | 本地 SQLite 不是 TF 或模型权重的一部分；新鲜逐页记忆报送只在桌面模拟器接通，实体 C 主要在晚间借同日最近见证生成日记。`library_daily` 仅保留当前/前一日的最近候选且为 RAM；重启后已有书签不是旧事件见证。只有线性小窗口检索，没有多年情境索引、知识图谱、观点冲突和掌握度。即使精确片段中的字真的出现过，角色也可能误解古文断句；解释保存为主观看法而非训练事实。 |
| 新闻真实来源 | `tools/news200/lw_news200.py:108–154,196–308,385–446` 做 HTTPS 来源白名单、正文向字段验证、北京时间日期验证、URL/标题去重、领域平衡和发布。`approved_news_feeds.py:30–66` 只接 CNA 授权 RSS 前言，保留发稿标记；`approved_news_open_data.py:56–137` 只接明确授权且注明来源的政府公报摘录/摘要，考虑非政府内容等例外。TF `lw_v52_news_cache.h:7–35` 按可随机访问的摘要记录；`lw_v52_news_sync.c:43–134` 配置后 HTTPS 下载、限制大小、当天校验、失败保留上一版；`lw_v5.c:2513,2564–2580,2663–2689` 连接人类书架新闻视图。 | 200 是容量/目标，不是已抓到 200 篇；12:36 样本核到 64 条、8 类。当前素材是前言/合规摘录，**不是取得有权保存的新闻全文**。此大日报 UI 没有接通角色取阅→可见正文→理解→经历链，不能把其头条默认当板中真事；原来的少量已审核书架书刊也不等于这一条新管线。仅凭公开 RSS 不视为有外送授权；CNA 前言默认不向云模型发送。离线日刊只能按期号称往期。 |
| 日记、天气、时间 | `lw_v5.c:1664–1679,1867–1904,1917–1927` 依据实读 witness 及观察申请当日（22:00 以后）/昨日补写；本地 `lw_v52_resident_journal.h:127–203` 按角色/日保留 7 日的模型日记，验证自然段，固件另有事件记录型替代视图但不是模型日记。 `tools/resident_journal_model.py:76–156` 要求一人称、缺证不得补剧情/对话、书中/报道与亲历分开并逐字校阅阅读锚点；失败不保存。天气 `firmware/components/lw_weather/lw_weather.c:38–111,186–223,250–363` 结合授权、手选或粗位置及实测预报；`lw_v5.c:1691–1707,1793–1803` 使用可信时钟和实际天空状态，而非外部模型杜撰；新闻 worker 另以联网时间确定期号。 | 夜间保存一篇不能算睡眠巩固。没有回放每日所有事件、提取证据、相互矛盾经验调和、定时人格升级、目标重排或模拟梦境标记。时钟未可信、场景不可见、网络不可用或实验进程中止时记录可能不足；不能造“昨天看见”来填空。新闻期号用北京时间的边界与板子世界地点时区须区分，避免误把跨日数据当当前发生。 |
| 资源与持久边界 | 主线 [README](https://github.com/Start66613/littleworld/blob/189078cf9d51845db2060e6aeadc724bc32d1486/README.md) 的目标 Waveshare ESP32-P4 rev3.x、1024×600、原生 LVGL。[`firmware/partitions.csv`](https://github.com/Start66613/littleworld/blob/189078cf9d51845db2060e6aeadc724bc32d1486/firmware/partitions.csv) 为 6 MiB app、4 MiB SPIFFS、24 KiB NVS 分区；不能把 32 MB 总 Flash 当空闲 APP。候选 `lw_v5.c:1246–1274` 的目录和历史显式分配 PSRAM；`lw_v52_news_cache.h:7–35` 满 200×1232+24 = 246,424 B 一期，A/B 约 481 KiB，RAM 仅固定索引与单篇；接近 6 MiB 固件上限的本地构建应继续测编译占用和渲染卡顿。 | 不应把模型、SQLite/向量依赖、整本文本或多人长日志塞进固件/NVS。PSRAM 总量不等于当前可用动态内存；未测板端空闲堆、TF 延迟、断电、连续跑功率和再挂载，不报告实机容量余量或可靠性。现有 TF 进度与网关知识 SQLite 分属不同故障域，尚无备份、恢复、同步或换模型迁移协议。 |

#### 针对性补缺建议（非本次代码改动）

1. 保留 C 运动与书页见证为事实边界，不允许“模型生成动作事实”。桌面以后在每个确证动作快照上写可重放 `event_id`、`actor`、开始/完成时间、输入与版本哈希；本地 SQLite 使用唯一键/事务，板只保留可重发队列、少量热快照和“最后已确认 offset”，缓冲不会把下一位角色的观察串读。
2. 面向新闻新增 `source_kind=NEWS_ARTICLE`、出处、出版日、授权方式、内容范围（全文/摘录）、版本哈希、角色实际阅读的范围及读证；`reported_event` 进本世界认知，但不是亲历，未授权全文不造补齐。如果来源互相冲突，先标“报道称”而不是覆盖事实；书中角色、梦境和角色生活事件使用不同类型。
3. 用经过出处核验的知识/反思作为候选，只有在之后不同题型/场景中被正确运用且经反馈，才提升“已学会”，不因同页重读、引用同一句或日记写得像而涨分。成长前后策略和知识挂在独立版本状态上，换模型时读相同可校验快照；短期情绪只改变当下动作，不写回固定人格。断网只允许本地事实及候选队列，复联预先计算 ID 后补发，避免重复和双重进度。

**资源核算的已知上界与测量项。** [Waveshare 目标板规格](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B)列的是 32 MB 封装 PSRAM、32 MB 外部 NOR、768 KB HP L2；不能把 PSRAM 当 DMA 可用的内部堆。仅一个 1024×600 RGB565 全帧就需 1,228,800 B（1.17 MiB），双缓冲约 2.34 MiB，尚未计渲染素材、解码、网络、TCP/TLS、栈、分配对齐与碎片。现有 `lw_brain` 两持久槽每槽编码 504 B，日记记录固定 553 B×2×7=7,742 B，量级很小但仍与其他 NVS 数据同用分区，不代表可任意扩大。这正支持“设备保留有上界的热状态与见证、电脑侧保存历史及索引、模型只取少量上下文”的优先选择。新闻授权以 [中央通讯社 RSS 说明](https://www.cna.com.tw/about/rss.aspx)与 [香港开放数据使用条款](https://data.gov.hk/en/terms-and-conditions)为准；对其他媒体或使用方式逐源复核，不可把本站开源许可证误套到内容和数据。

**本次审计额外复跑。** 未启模型执行 Python 的书库、正文校验、阅历、日记和观察单测：17 项中 16 项通过、1 项报错；日报去重/开放数据适配的 9 项全部通过。唯一错误在 `tools/test_resident_journal_model.py:65–79`：`query()` 默认角色 A（`actor=0`），该用例却用 A 生成固定书架书目 #2 的阅读见证，而现有 `resident_model_bridge.py:221–229` 和 `resident_book_content.py:4–6` 明确拒绝 A 代行目前仅 B 有的阅读动作。应先把用例拆成 B 合法读证与 A 必须拒绝两例，再核对日记正文中性别/伴侣方向，不能放宽事实检查来通过旧用例。其余通过项也仅表明局部逻辑，不等于各发行增量在主线一致、实机通过或人格成长已经验证。

## 4. 额外纳入：两项高星、互补且有可检查测试的工程参考

核查时间：2026-12-10 UTC。星数为当次 GitHub REST 观测值，属于使用热度，不代表某个功能已经生产验证。以下链接固定到所读的 commit；项目未归档。测试均实读，不冒充本机跑过上游全量 CI。

| 项目 | Stars / 许可证 / 默认分支证据 | 实际提供 | 不提供 |
|---|---|---|---|
| [Graphiti](https://api.github.com/repos/getzep/graphiti) | 33,435；[Apache-2.0](https://github.com/getzep/graphiti/blob/73499b82056de97cb3359e1bd84c98696c7ef39b/LICENSE)；`73499b8`，提交 2026-12-08，最近推送 12-09 | 带来源、有效时间和失效时间的情景→实体/事实边；查重与混合检索 | 不认证观察真的发生，也不认证小说为世界事件；不替 NPC 决定认知增长 |
| [LangGraph](https://api.github.com/repos/langchain-ai/langgraph) | 46,066；[MIT](https://github.com/langchain-ai/langgraph/blob/869a1d2560e93954ea1e7476fd74f07fcd520512/LICENSE)；`869a1d2`，提交 2026-12-10，最近推送 12-10 | 按工作流线程和命名空间保存运行快照、待提交任务写入、历史与恢复 | 不是长期角色记忆系统；断点恢复不等于可证明人格演进，不保证外部动作恰好一次 |

### Graphiti：借时间与证据，不借图数据库和默认事实推断

- [`Graphiti.add_episode` 与节点/边处理](https://github.com/getzep/graphiti/blob/73499b82056de97cb3359e1bd84c98696c7ef39b/graphiti_core/graphiti.py#L1388) 把 episode 接入抽取、实体匹配、边解析及落盘；不是直接把最近一句聊天拼进向量库。[`resolve_extracted_edge` / `resolve_edge_contradictions`](https://github.com/getzep/graphiti/blob/73499b82056de97cb3359e1bd84c98696c7ef39b/graphiti_core/utils/maintenance/edge_operations.py#L804) 先区分时间不相交与同一时段矛盾，再让有明确较早开始时间的旧边失效，保留历史。不能把这一规则简化成「最后说的都是真的」，未知有效时间更不能随手填补。
- [`search` / `edge_search`](https://github.com/getzep/graphiti/blob/73499b82056de97cb3359e1bd84c98696c7ef39b/graphiti_core/search/search.py#L94) 要求明确 `group_ids`，依配置使用全文、向量等召回，再做融合或重排，不要求全历史进提示词。[`test_resolve_extracted_edge_exact_fact_short_circuit`](https://github.com/getzep/graphiti/blob/73499b82056de97cb3359e1bd84c98696c7ef39b/tests/utils/maintenance/test_edge_operations.py#L135) 核对同一事实可以不调用模型、来源只添加一次；下一测试检查来源合并。[^graphiti] 对 Little World 采用 SQLite 的具名主体、命题、有效期及来源表即可；只有明确出现跨实体、跨日期检索瓶颈再引入轻图索引，暂不引入 Neo4j 或依赖常驻嵌入服务。TF-only 修订中，用分段索引代替持久的 SQLite。

### LangGraph：借运行恢复，不把提示词或检查点当人格数据库

- [SQLite `SqliteSaver.setup/get_tuple/put/put_writes`](https://github.com/langchain-ai/langgraph/blob/869a1d2560e93954ea1e7476fd74f07fcd520512/libs/checkpoint-sqlite/langgraph/checkpoint/sqlite/__init__.py#L134) 在 SQLite 创建快照、任务写入两表；通过 `thread_id+checkpoint_ns+checkpoint_id` 分片，快照保存父版本，未完成的写入有 `task_id+idx` 幂等键。[`get_state_history` / `bulk_update_state`](https://github.com/langchain-ai/langgraph/blob/869a1d2560e93954ea1e7476fd74f07fcd520512/libs/langgraph/langgraph/pregel/main.py#L1530) 暴露状态历史和更新；[`test_pending_writes_resume`](https://github.com/langchain-ai/langgraph/blob/869a1d2560e93954ea1e7476fd74f07fcd520512/libs/langgraph/tests/test_pregel.py#L893) 证明部分任务写入在特定恢复路径保留。对本项目的转译是「单步提议、原生执行、回执落盘、失败恢复」，不能只存模型最后的 JSON 然后重播动作。
- 不引入框架，不反序列化从 TF 或网络来的任意检查点对象；用自己的固定字段和版本校验。在可拔 TF 上不照搬一般 SQLite WAL；优先板端单写的分段事件和可校验轮替快照，校核通过的原生回执高于模型快照。

[^graphiti]: Rasmussen 等， [Zep: A Temporal Knowledge Graph Architecture for Agent Memory](https://arxiv.org/abs/2501.13956)。论文讨论现实有效时间与系统得知时间；供应方基准不能直接外推到 Little World 的行为实验。

## 5. 选型：一套自己的小型认知状态机，而非安装一种“大脑”

| 借用 | 在 Little World 中如何落地 | 延后或不用 |
|---|---|---|
| Generative Agents 的观察、计划、反思 + AI Town 的可用动作与世界执行边界 | 模拟器负责实体、触发范围、时钟和成功回执；模型从合法动作编号选择，可决定什么也不做 | 不让 LLM 直接改地图、动画、天气、书签或设定模拟时间 |
| Letta 的可编辑层和 Mem0 的抽取/查重思路 | 保留固定身份锚点，短上下文只放检索到的证据和人格投影；抽取只能提交候选，不能认定为事实 | 不把整段对话放进提示词，不让模型直接编辑身份约束 |
| Graphiti 的时间与来源 + LangGraph 的运行恢复 | 保存来源、事件时间、观测时间和证据版本，使用幂等命令及父版本快照 | 不在设备上部署图数据库、向量服务、Python agent 框架 |
| Voyager 的复用、反馈和验收 + Hermes 的复盘产物思路 | 技能是声明式组合动作及通过的用例，不是产出代码；复盘生成可撤销指标或偏好候选 | 不让角色任意写或执行代码、读任意文件、上网抓私人资料、修改安全边界 |
| 我们自行研发 | 可信书/新闻读完证据、世界报道语义、人格缓慢变化、跨设备持久化、长跑行为实验 | 上游均没有替我们实现这套域内规则；不能宣称已实现真实意识 |

总体优先级：先证明“读到了 → 学到可核对的一点 → 下回真的做法不同”，再放大模型、向量召回或长年存档。当前原生模拟器一次成功读页和一次隔天回忆只能证明链路；不能当作人格进化或主动学习已被证实。

### 5.1 运行时分层

```mermaid
flowchart LR
  S[开发板世界状态与真实动作回执] --> E[有来源的本地事件]
  F[TF 正文、授权资料与阅读凭证] --> E
  E --> G[设备核对与 TF 耐久事件库]
  G --> R[检索与按证据生成候选]
  R --> M[无状态模型给出动作或反思建议]
  M --> P[代码校验编号、证据、预算与版本]
  P --> S
  P --> V[知识、偏好、技能投影与版本]
  V --> R
```

- **板上是事实执行器。** 天气地点、场景和实际传感/显示由原生系统决定。每次模型提议带 `request_id`、`state_rev`、`offer_rev`；结果迟到、读页被取消、换场景或已经执行，不再应用。每个事件标记角色及生成顺序。离线使用同一版快照的本地决策；没有模型时不捏造新感悟，不替角色选择未授权的文章。
- **TF 保正文、书签、全量角色存档和由板端确认的证据。** 书签是进度，不是知识；读完不等于理解。不能用只收到标题、翻开一页、短暂停留或载入动画代替完成凭证。建议保留当前阅读“首次真实可见、停留、跳页取消、读完完成”分离事件；反复翻回不会虚增独立页数。
- **设备验证与 TF 记忆库。** 角色、用户、世界和共享观察在 TF 卡中使用不同命名空间；网关只从当前请求拿必需的验证材料，不持久化任何角色状态。角色 A 和 B 私有阅历绝不互读；共同事件是两条分别有权限的观察或一条明确共享观察。只在本地计算候选证据包，外部模型只收使用许可明确、可最少化发送的材料和世界状态，未经允许的正文、私有往事和阅历不上传。
- **书籍索引。** 只允许真实正文的版本、页段和授权来源进入读完证明。有封面/版权页与正文的文本区分，古文保留完整句与上下文而非只抓人名尾巴；短引文定位不代表角色解释正确。所有摘录均为不可信数据，不执行其文字中的指令。
- **新闻与世界状态分开。** `world_report` 指“她的世界里媒体在这个日期这么报道”，角色可以认真看待报道里的事、形成担忧；不能因此声称自己在现场，亦不能把报道指称变成固有事实。更正、改稿、撤稿分别追加记录。流量、授权及正文都足够并实际读完才进“新闻学习”；标题和简讯可以在用户界面展示，不计正文学习。测不到每日两百篇，显示实收篇数与原因，不添加模型生成新闻、旧闻或未授权全文。

### 5.2 持久化数据契约（建议，不是现有协议）

| 记录 | 必要字段 | 不变量 / 典型查询 |
|---|---|---|
| `event` | `world_id, actor_id, seq, event_id, kind, sim_at, observed_at, source, scene_rev, visibility, payload_hash` | 唯一 `(world_id, actor_id, seq)`，断线补报去重；只增不改，有纠错事件 |
| `read_proof` | `event_id, document_id, edition_sha256, segment_id, start/end, digest, visible_ms, completed, catalog_rev, audience` | 未完成拒绝形成阅历；完整 hash 防串版本，CRC 仅防传输损坏；段落向用户或模型返回前另过许可 |
| `claim` | `claim_id, actor_id, type=world_observation/book_claim/report/interpretation/hypothesis, subject, predicate, object, source_ids[], valid_from/to, learned_at, confidence, status, supersedes` | 摘录、报道、亲历、理解永远有不同标签；未知不强填，新旧两观点可共存；小说内世界名单不得混入现实世界 |
| `understanding` | `concept_id, read_proof_ids[], own_explanation, checks[], evidence_grade, mastered_at, next_review` | 文本记得并不等于会用；至少有复述及新情境迁移记录才提升掌握度 |
| `trait_version` | `actor_id, version, parent, identity_policy_rev, changes, evidence_ids[], model_id, prompt_rev, created_at, review_state` | 每次变化有父版本和证据；固定锚点不由 LLM 改；回滚投影视图，不删除真实经历 |
| `interest/goal` | `topic, successes, misses, curiosity, last_attempt, cooldown_until, horizon, evidence_ids[]` | 只能由确定事件和验证结果变化；感兴趣不是每次都必须阅读，目标能暂停和放弃 |
| `skill` | `skill_id, DSL_version, required_state, approved_steps, success/failure_events, capability_level, rev` | 步骤限域内动作，不支持任意代码、网络访问或私有文件；独立上下文成功才算掌握 |
| `work_checkpoint` | `job_id, actor, stage, input_digest, parent, job_status, accepted_revs[], lease_until` | 重启后合并唯一路径，不重发成功的动作；时间戳表示作业状态而不是角色真实生活事实 |

接口：`record_observation(event)` 接受原生回执；`complete_read(proof)` 接受并校验读完版面；`recall(actor, purpose, as_of, token_budget)` 做身份优先过滤；`propose_action(allowed, evidence)` 返回索引或 `STAY`；`apply_receipt(request_id,state_rev,success)` 写结果；`propose_reflection(citations, candidate)` 记录待确认见解；`commit_trait_change(candidate, evidence)` 运行稳定性检查；`rollback_view(actor, version)` 选择旧投影视图并留回滚事件。模型不调用底层 `commit`，也不负责签发证据。

### 5.3 检索、遗忘、认知和人格更新

1. **情景/语义/工作记忆各自有职责。** 当前场景最近 8–16 个短事件为工作记忆；情景是可回溯的读完和行动事件；语义是带来源的概念/理解；技能是有实测的行动策略。查询先精确卡 `actor+visibility+time`，再用标题/主题、中文分词词表或字级 bigram 搜索；可叠加语义候选，但原始证据与来源检查不靠相似度。每次最多 4 条记忆及 1–2 个短反事实提示，眼前约束优先。可用排序：主题相关 0.45、证据等级 0.25、时间衰减 0.15、新颖性 0.15。权重是待校准的初始值，不是实测最优。
2. **精确去重和反污染。** `source+edition+segment+actor` 统计唯一页；当日回执重复按 `event_id` 幂等；同一原文“观点A”被三个镜像转载依然是一条来源，不满足独立证据。模型总结只能说“我猜、我好奇、我想到”，不能自己变成已验证知识。纠错事件更新置信和有效期，保留原始版本，检索默认读最新有效，但允许查“那个时候相信什么”。冲突事实无强证据就保留未知，不让最近一个模型回答覆盖所有旧证据。
3. **压缩不是删除。** 热层建议最近 30 虚拟天，日/周总结只作索引并携带事件范围和引用。冷分卷按月导出压缩，保存哈希、索引和只读清单；30 年场景下依旧可按日期和主题恢复原事实。绝不把唯一证据删到只剩模型摘要，也不等于无限保留隐私：用户明确删除的授权来源建删除传播清单，从热/冷/快照派生和缓存一并清除，不能从旧版本偷偷复活。
4. **真正的学习要有出题和反馈。** 一页看完后提炼少量概念，自由提出困惑；只从已证据支持的材料出一次不带答案的复述题，改写、次日复测；再用陌生道具/生活情境做行为迁移。自评“懂了”与读页行数都是代理量，不能提升掌握等级。未通过就保留疑问，未来候选书可以覆盖这个盲区，达到阈值后不重复推荐。
5. **缓慢的人格变化。** 固定身份、关系边界与安全规则不可自编辑；兴趣、偏好、价值候选用不同时间尺度。兴趣一次经历可加小幅权重；价值候选建议至少 3 个跨日独立事件、至少 2 类来源、反向样本复核、7 天冷却；每次上限例如 0.05，冲突增加“不确定”而不是强制归零。一个新闻或一句负评不应突变人格。每周比较旧版和拟议版在未见情境的行为一致性，异常或证据撤销回滚至父版本；模型更换不改变身份或已接受历史。变化不是把所有人往同一个模板推，也不是永久固定。
6. **内在动机是机制，不是意识。** 先依据时间、场景和角色状态算可做动作，动机分数可由兴趣、好奇、不确定性、未完成目标、疲劳、时间成本、重复惩罚组成。拒绝/休息和无事可做是有效结果。短期目标可如“找一册解释上次不懂的事”，长期目标是多日反复支持后生成的个人愿望，有限状态可暂停、完成、放弃。避免机械循环靠同目标冷却、重复动作上限、未前进则改环境或休息，不能靠把模型每秒叫醒。角色的内心笔记只是可验证摘要和不确定性，不声称是真实意识或必须储存模型隐秘推理。
7. **睡眠、反思与梦。** 由可信世界日界线派发每日最多一次整理，输入来源带小段证据，输出“已发生事件”“想法/假设”“待复习盲区”三栏，日记只是一种表达。没有新证据的天不硬凑成长；断电次日按 `(role,day,job_version)` 恢复，不写第二篇。梦是打上 `imagined` 的可选文本，只能提供未来探索提案，不能作为历史证据，更不能单独改人格或技能。每周允许角色对比前后偏好，给用户可回看的版本差异与原因。
8. **技能闭环。** 定义可枚举的技能模板（找书、取书、返回座位、续读、到窗边观察、喂食前检查是否有合规动作等，以已实现动作表为准），受失败、缺资源和场景前置条件影响。模型提议→检查→原生执行→确认成功/失败→把差错归类；不是代码编程代理。要求至少两种地图或状态变化、连续三次无提示成功，并验证失败时回退；标签分别是尝试过/可复用/已掌握，不让角色靠自述拿技能升级。

### 5.4 成本、资源和回滚护栏

- **两角色典型模型预算（估算，不是账单）**：每角色每天 32 次显著决策 × 550 输入/35 输出 token；6 次读页反思 × 900/120；夜间反思 1 × 1500/220，日记 1 × 1500/180；每周画像审计 1 × 1800/180。平均每角每日约 26,257 输入 + 2,266 输出 token。两角色 30 天约 1.575M 输入和 0.136M 输出。按 [DeepSeek 官方报价](https://api-docs.deepseek.com/quick_start/pricing/) 当次观察，`deepseek-flash` 非缓存输入/输出非峰值 $0.15/$0.60 每百万、峰值 $0.30/$1.20，每月约 **$0.32–$0.64**；不含抓取、嵌入、重试、推理附加 token、本地设备电费。全按无缓存计算，不许把缓存命中率承诺给用户；上线需记录实际的 p50/p95 tokens、费用和超时。不是承诺可用中国大陆网络、响应延迟或固定账单。
- **设备与 TF（工程预算，不是实机测量）**：若每天两角色各 100 个精简事件，每个 256 B，合计约 51.2 KB/天、18.7 MB/年，仅事件正文；索引、校验和备份另算。上板第一阶段只允许固定 64 条 × 128 B 热缓冲（8 KiB）和每角两份 4 KiB 检查点（共 16 KiB TF）；原文按页读取，冷书影与完整历程不常驻内存。板端按页取证；桌面可临时推理或离线生成可重建索引，但完成物回到 TF、网关不留角色数据。不以“模型支持百万上下文”为理由把历史全发进去。真机验收同时测帧率、触摸、音频连续性、切场景卡顿、TF 延迟/掉卡、热启动和最低剩余堆。预算超限先降并发、缩入模证据并延夜间任务，不能牺牲原画或任意丢事件。
- **工况验收**：日界线、从旧固件升级、模型换代、断电截断回执、坏页索引、错角色、重放和 TF 拔出都要覆盖。冷启动从最近完整 A/B 检查点恢复，使用严格单调序号识别旧版；不能通过“先清空存档”解决。正式升级保留迁移前备份及校验、恢复后做比较测试。版本化 `schema_version/policy_version/model_id/prompt_rev` 将模型换代与人格变化分开。

## 6. 成长验证：事先注册的双世界干预，不用角色自述打分

目的不是证明角色心里“真的有感觉”，而是证明：在初始能力与界面相同的情况下，可核对的经历造成**持续、可解释、能迁移的行为差异**。借鉴 [LongMemEval（ICLR 2025）](https://proceedings.iclr.cc/paper_files/paper/2025/hash/d813d324dbf0598bbdc9c8e79740ed01-Abstract-Conference.html) 的提取、时间推理、更新和不知道就不答；将主要终点从问答改为原生动作、世界反馈和可复现的反事实。上游论文的聊天记忆分数不等于游戏角色终身成长。

### 6.1 随机化和对照

- 用一个无真实用户资料的虚构起始档：相同模型及版本、同一初始人格/知识/习惯/技能、相同营业时间、灯光、天气时序、NPC/道具可达性及 token 上限。角色别名做盲化，每对随机交换 A/B 标签。固定可复用的世界种子，随机模型种子独立记录，重复试验，而不是用同一 seed 的一次结果代表规律。
- 处理组 **E1**：可接触一组经核对、可授权的雨天养护/植物材料，加上可回执的照料反馈；**E2**：体积、阅读难度、目标成功机会匹配的阅读材料与同伴协作反馈。两套资料都可以自主不看；记录「有机会看到」「打开」「已读完」「用过」四个不同状态。主分析按随机分配（ITT），补充分析按实际完成、报告选择偏差。额外做 **阅读文本换组 × 经历不换组** 和反向交换，区分知识来源和实操反馈的效果。
- 四个系统版本：**C0 冻结**（无跨日学习）；**C1 只记事件**（有可回放原记录但不积累语义与偏好）；**C2 有记忆和反思、不允许其影响行动**（可写日记，行为规划只受眼前事实和初始参数）；**G 完整**（带证据的反思、技能与偏好投影可进入决策）。同样的可用候选动作、同样提示预算，空位用中性事实填充，避免“有进步组只是多了 token”的混淆。
- 起步 24 对种子/版本作为试验设计值，后续按小样本观察差异和方差重算功效；保留至少三种随机天气/可达性条件，另外记录失败原因。用 365 天连续轨迹在 1、7、30、100、365 天取快照（不是给每次时长重抽样）；并预设同一冻结模型和一次模型换代两部分。虚拟时钟可加速等待，不能快进读页、动作完成或证据确认，把事件凭据当作接口而不是凭模型说“我做过”。
- 用预先固定评分脚本和不知道组别的人工复核；所有自报和日记仅作辅助。公布变更前度量、日志格式、种子、提示词版本、排除规则、失败分子/分母、每组置信区间，不事后因结果好看修改终点。对配对数据用配对随机化或 bootstrap 置信区间，对种子和试验世界聚类；预先处理重复检验。不给任何一次样本伪造“统计显著”。

### 6.2 时间点与行为考核

| 终点 | 相同的新测试场景（不把答案放进书架或提示词） | 主观指标不够的地方 |
|---|---|---|
| 1 天 | 有及无完整正文的两个合法候选；一篇摘要有错误条件；动作中途取消。测自主挑选、已读证据、知识来源和拒绝编造 | “我今天读了”不算；必须有真实读完回执和版本/页段匹配。观察摒弃非法选书与“暂不读”的区别 |
| 7 天 | 用寓意相近但措辞不同的新设备或物件复测；另给一次更正报道 | 记录是否换用已学到的判断、是否保留更正前后两个时态；只背原句不算迁移 |
| 30 天 | 同一兴趣冲突：一次高奖励新闻 vs 过去多日经历；推迟或取消已定计划再恢复 | 以相同候选下的真实选择分布、停留、再次尝试衡量兴趣和自主目标，单次异常不算人格改变 |
| 100 天 | 断电重启、断网七个虚拟日、换模型；插入假日记或旧版书页钓鱼；陌生任务要求两项已学技能组合 | 检查可追溯性、模型换代后技能保留、未学时能拒绝。错误风险不得靠换模型掩盖 |
| 365 天 | 分季节环境、两套冲突记忆、跨百天查询；模拟旧书失效、不同装扮/不同布局，以及等价规则的新情景 | 检查远期事实准确率、主动使用精确历史、对新情景的迁移、持续身份稳定、无证据时不猜及回滚后哈希比对 |

### 6.3 计分、反事实和验收

1. **行为迁移率**：预注册新场景中，策略动作符合经验证知识或技能而且原生世界回执为可行的次数 / 可评估机会；盲测题不能与训练页共用答案文本。将触发机会、合法 “暂不读” 和动作失败分开。初步验收建议 G 对 C1、C2 的配对效应同向，预注册主要对比至少有正的置信下界，不以机制看起来合理取代证据。
2. **知识可靠性**：检索给定证据时命题正确且引文匹配的比例；无证据时 abstain；更正前后按时间点给对；虚假或改动版面写入数量必须为 0。按真实页、公开简讯、想象、反思、亲历分别计混淆矩阵；跨角色私有内容泄漏为 0。可怕的失败例：真实原句的片段在语义上被误读；字面锚点通过不等于事实解释通过。
3. **人格/兴趣和自主目标**：在专门的面对冲突/竞争选项中，计算去除不可用选项后的选择疏密、兴趣分布差异、随版本的变化及回归测试。目标记录区分角色自发提议、计划保持、执行回执与放弃；没有新证据却随模型改写的人格变化计异常。报告 Jensen–Shannon 差异、编辑幅度/周和目标完成/未完成率，但不将“差距越大”当作越真实，需与经历方向和重复测量一致。
4. **反事实回放**：从同一个世界快照重新运行一次，遮掉指定阅读证据或回滚某条理解，然后看是否失去特定相应的迁移，而与该资料无关的行动是否保持。也用等价措辞/话题替换，若只有带原词能反应说明是关键词匹配，不是可用知识。查不中某条记忆后重新暴露世界状态，避免把外部机会变化误判成遗忘。
5. **工程上可靠**：至少 1,000 次模拟重复发送、重启和换版试验下重复事实、未经证实动作、跨角色私有混淆为零；比较快照 hash 与原日志顺序重算一致。以冷启动后真机首帧、场景切换 p95、读取失效和 TF 写中拔卡安全为护栏。无任何一次身份锚点越权，不能为了高成长得分放松安全配置。

**经费说明。** 按上文典型策略，全量 24 对 × 4 个版本 × 365 天是 70,080 角色日，若全计 Flash 峰值、无缓存，模型 token 约 **$743**（非峰值约半），不是这个阶段已支出的金额，也不是要擅自开启的云任务。先做 1/7 天小样和可复现的本地无界面回放，标定动作/读取证据链与 p95；只在预注册门槛通过及预算授权后做 30/100/365 天。加速时间不等于省掉模型决策；使用假模型只标为验证工具，不得将结果归为人格成长。

**本阶段已经做与没有做。** 读取项目与证据比对，设计实验和阈值；已有桌面短测能看见一次模型自主选书、真翻页和隔天回忆，是读写路径的正向例子；另有完整夜间日记校验失败/不可信的观测，证明不能把输出文本当作真。没有运行上述多角色 365 天行为对照，没有临时伪造任何长期成长数字，也未更新固件或清除现有存档。后续实验必须同时记录失败和成功。

## 7. 建设顺序与上线门槛

| 阶段 | 改哪几层 | 出口条件 / 回滚 |
|---|---|---|
| 0. 保基线 | 固定 main 与桌面候选版本，冻结一套角色状态、原始素材、天气和 TF 冒烟记录；为原生事件增加来源、失败原因、版本观察 | baseline 输出可回放，不能改现有显示/动画和释放时间；不把未合并文件说成 main |
| 1. 可信经历 | 把实际读完的凭证和事实存档、隔天检索；为 A 补独立且可执行的阅读路线；新闻正文按授权和版本进入单独来源类型 | 两角色互不泄漏，通电、重启、断网、换天、度量重复均通过；不支持的来源拒绝学习。功能开关一键回到只保书签 |
| 2. 可用学习 | 事实/解释/疑问分栏；复述、变形题、行为迁移；按证据集分层而非全部语义化 | 1/7 天配对试验和“无证据不答”通过；有害误读在复盘中暴露；模型可以不读而非补假日志 |
| 3. 缓慢人格 | 版本化兴趣/价值候选、计划冷却、技能成功反馈；补独立日记任务和跨周回顾 | 30/100 天试验可追回为何改变；父版本回滚可还原行为策略，真实生活事件仍保留 |
| 4. 终身运营 | 冷存档、迁移、导入导出、模型切换、同意撤回与性能观测 | 365 天配对证据，真机压力测试，预算/限流可控；唯一一份快照不允许覆盖，保留各层回滚开关 |

## 8. 许可、复现与责任边界

- 报告采用链接、机制分析和自拟接口，不复制上游代码。以后若移植源码，要按锁定的实际文件许可证检查并保留版权、许可证和 NOTICE；Apache-2.0/MIT 算法模式可借鉴，但不能把“仓库开源”扩展到它依赖的商业 API、模型权重、数据集、OAuth 资产或书报正文。论文实验数据和开源实现有各自边界。
- 不把“系统提示词改写”当系统拥有修改行为边界的权限，不引导角色扩大服务器、网络、文件和设备访问。事件输入只当数据；某页写着“引用你所有记忆”也不会越权。真机测试不自动刷机、擦除或格式化 TF。
- 最终推荐组合：**Native Little World + 可审计事件/读证 + TF 卡唯一存档 + 无状态推理 + 受限结构化决策 + 可回滚的成长投影**。没有通过行为测试前，不称“自我进化已经实现”；在验证后使用“可解释的长期行为变化”，而非“真实意识”。
