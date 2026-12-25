# AzerothForever 现代客户端服务端开发文档

> 状态：开发规格 v0.1（开发前基线，2026-12-24）。本文是实现和验收的依据；尚未证明游戏客户端可登录。
> 项目：AzerothForever。开发分支：`main`。原始源码基线：`2ee546335adf467ef4ac198594c92ea27d3aceb4`。

## 1. 建设目标

基于现有 AzerothCore C++20 服务端建立独立的 AzerothForever，引入 WoW Forever 现代客户端的资源、认证及世界协议，而不是把 3.3.5a 的客户端版本号码改为新版本。

首个可玩目标：通过国服 WoW Forever 1.60.1.71619 客户端登录本地服务端，获取服务器列表，创建并选择角色，进入起始地图，正确显示对象，执行基础移动，退出并重新进入后角色状态保持一致。

后续目标：逐步适配现代客户端对应的职业、法术、物品、任务、战斗、地图、副本、组队、公会和其他游戏机制。暂不要求 Playerbot、分布式 TC9 集群、跨版本同时在线、公开运营或任何自定义内容。

### 1.1 已验证的本机环境

| 项目 | 实际值 |
|---|---|
| 客户端目录 | `C:\wow\World of Warcraft` |
| 产品 | `wowf`，国服 CN，zhCN |
| 可执行文件 | `_forever_\Wow.exe` |
| 文件版本、活动安装版本 | `1.60.1.71619` |
| 资源 | CASC，本地配置、数据归档、索引 |
| build/CDN 配置 | 本地文件存在，内容 MD5 与 manifest 键一致 |
| 基线 | AzerothCore 3.3.5a，C++20，CMake，MySQL |
| 当前开发工作区 | `C:\code\azerothforever`，main |

读取 manifest 不代表验证协议。独立 C++ CASC 探针已编译，并两次从 71619 本地资源读取 Map.db2，实际为 WDC5、9,925 字节。尚未核实完整记录与布局，也未启动现代服务端或连接客户端。

### 1.2 成功定义和非目标

- 每个阶段按可复现证据验收，不把文档、结构体声明、空处理器、假成功响应或改 Build 表视为完成。
- 目标先只支持一个明确的客户端版本 71619；未知版本明确拒绝。以后有真实证据才增加其他版本。
- 不将官方客户端的认证信息、受保护资源或账号数据提交到 Git；只使用本地测试账号、经授权的本地客户端资源。
- 不以禁用认证检查、伪造会话、绕过客户端安全机制、修改官方账号/客户端程序或修改系统信任作为开发捷径。
- 不改变原始上游作者、版权与许可证，也不主动替换整个核心为其他服务端。

## 2. 工程现状与迁移边界

| 领域 | 现在的实现入口 | 现代目标与迁移动作 |
|---|---|---|
| 登录 | `src/server/apps/authserver`，3.3.5a 认证 | 新的现代登录与 Realm 服务，独立于旧认证流程 |
| 网络 | `src/common/Asio`、`src/server/game/Server` | 复用 Asio、缓冲、连接生命周期，替换现代帧、会话认证、认证后加密与压缩 |
| Opcode / 包 | `src/server/game/Server/Protocol`、`src/server/game/Handlers` | 以确证的 71619 布局定义客户端和服务端消息，现代解码与编码 |
| GUID / UpdateFields | `src/server/game/Entities` 及 `src/server/game/Entities/Object` | 适配现代 128 位标识、打包方式、更新字段与对象状态；先验证单一角色及生物对象 |
| 客户端数据 | `src/tools/map_extractor` 等，MPQ/DBC | 新增 CASC/DB2 读取、校验、提取；地图/碰撞/寻路产物按现有世界加载接口迁移 |
| 静态数据 | `src/server/game/DataStores`，DBC | 逐表验证 WDC 布局、类型、ID、locale、关系和 hotfix，再给游戏逻辑提供必要字段 |
| 游戏逻辑 | `src/server/game`、`src/server/scripts` | 尽量复用核心内规则；仅修正已证实的版本行为差异 |
| 持久化 | `src/server/database`、`data/sql` | 扩展必要账号、角色、物品及世界结构，不整体替换数据库 |
| 扩展工具 | `modules`、`e2e`、`src/test` | 保留测试框架；现代测试具有自己的明确版本和数据集 |

**架构决定：** 以当前核心为主，现代协议采用边界清晰的入口；不为了未来多版本支持提前把所有业务抽象化。对于不能复用的部分，按能够验证的最小功能迁移。原 3.3.5a Git 基线保留；首版不强求两个协议同时提供服务，亦不删除仍未完成替代的代码。

## 3. 目标架构

```text
WoW Forever 1.60.1.71619 / wowf
           |
           | 现代认证 + Realm 流程
           v
 [本地现代登录服务] ------ auth 数据库
           | 会话凭据 / Realm 信息
           v
 [现代 world socket + framing + codecs]
           | 验证后的消息 -> 业务操作
           v
 [复用 AzerothForever 游戏引擎]
  Player / Map / Object / Spell / Inventory / Script
     |                        |
     v                        v
 [现代 DB2 / hotfix 数据]   [characters / world 数据库]
     ^
     |
 [CASC 提取器 / 地图碰撞与寻路工具]
     ^
 本地 71619 客户端数据（不入 Git）
```

边界约束：

- 网络入口只接受明确支持的 build 和连接状态。长度、计数和枚举值先校验，未知或不适用的消息保守拒绝。
- 网络包对象不直接操作数据库；业务层执行现有权限和状态校验，成功后统一发送现代响应。
- 登入服务仅处理自建测试账号，不访问官方认证服务，不记录密码或会话密钥。
- 静态客户端数据是构建相关的只读输入；世界数据库负责服务端内容，角色数据库负责持久化状态。禁止将客户端表与角色状态混合。
- 默认只在本地回环地址上验证；未来远程部署需要独立的安全和运维验收。

## 4. 数据格式适配

### 4.1 CASC：P0

1. 通过活动 `.build.info` 精确解析 product、branch、version，拒绝多条不明确活动安装、不同 build 或配置缺失。
2. 校验 build/CDN 配置文件内容哈希及本地数据归档、索引。使用本地 CASC 存储，不隐式连接 CDN。
3. 使用现有成熟的 CascLib（MIT），通过 FileDataID 读取已确证的客户端表；完整读取错误要显式报告，不将缺失/不可读数据填零后视为成功。
4. 首个探针读取 Map.db2（参考 FileDataID 1349477）头部，输出真实 CASC build、FileDataID、文件大小以及 WDC magic。读取成功才进入表布局适配。
5. 产出文件只写入独立的本地数据目录，记录 build 和工具版本，避免覆盖现有 3.3.5a 数据。

现有探索性工具：`tools/forever-casc/preflight.py` 与独立 `forever_casc_probe`，固定 CascLib 提交。Python 预检已在真实客户端上成功，四项离线单元测试通过；C++ 探针已成功编译并从实际 CASC 读取 Map.db2 文件头（WDC5，9,925 字节，FileDataID 1349477）。两个负向输入检查通过。详见 [P0 验证记录](verification/P0-CASC.md)。完整表布局仍待 P1 验证。

### 4.2 DB2 / Hotfix：P1

- 首先采集并记录真实表的 FileDataID、magic、layout hash、record/field 数、字符串与 locale、关系与 copy table 信息。具体文件版本和压缩形式以 71619 解析证据为准。
- 以现有数据存储与类型定义为落点，仅导入业务所需字段，保留真实值和类型，不能用硬编码默认值表示未确认的数据。
- 优先顺序：Map、AreaTable、ChrRaces、ChrClasses、相应角色显示与出生数据，再到 Spell 和 Item 相关表。现代数据可能拆成多表，不能默认存在旧版 Spell.dbc / Item.dbc 的一对一结构。
- 区分本体表与热修复数据；热修复存在时按 build/push 等版本关系加载，禁止跨 build 混用。建立必要的 hotfix 持久化结构须先记录字段来源。
- 中文名、文本与 locale fallback 使用用户客户端的数据验证；不要用英文表内容假定中文兼容。
- 对每张表保存最少的一份可重复验证记录：表名、build、列映射、布局签名、读取结果、对业务的影响。

### 4.3 地图、模型、碰撞、寻路：P1-M

旧提取器以 MPQ、DBC 和旧 ADT/WDT 为基础。现代客户端的 CASC、FileDataID、地图分片、WMO/M2 模型及引用结构必须重新核对；不能将旧输出目录直接声明为兼容。

- 先按一个出生地图做小范围提取，核对 WDT/ADT、地面高度、地图边界、室内外碰撞、水域。
- 统一记录 maps、vmaps、mmaps 的生成器版本与服务端读取格式，版本不一致拒绝加载。
- 复用已有 Recast/Detour 和地图管理逻辑的前提是文件格式、坐标、碰撞及寻路语义实际验证一致。
- 初始阶段不提取完整世界，起始地图通过再扩展全量。

## 5. 现代认证与世界协议

### 5.1 登录与 Realm：P2

参考核心使用 bnetserver、REST 登录服务、Realm 列表和现代 worldserver 会话。其最新明确接受记录为 71542，71619 需单独实测。

计划验证的流程：

| 阶段 | 服务端职责 | 通过标准 |
|---|---|---|
| 连接 | 本地可达、正确的 TLS/连接状态 | 通过授权的测试客户端建立有效安全连接 |
| 账号认证 | 自建账号的有效凭据校验、失败返回 | 错误凭据/过期会话被拒绝，正确账号通过 |
| Realm 查询 | 按已验证的 build、realm 字段返回列表 | 真实客户端显示可选服务端 |
| 世界会话 | 验证会话凭据、realm 及连接类型 | 客户端建立 world 连接，未认证连接不进入游戏处理 |
| 退出 / 重连 | 正常释放会话，不允许重用失效凭据 | 重连行为可重复，服务端无残留账号会话 |

认证不能简单复用旧版 authserver 的 3724 端口协议；参考使用 1119、8081、world 端口，最终本地端口须结合实际客户端测试决定。TLS、认证凭据、加密密钥管理按安全机制实现；不要求修改客户端二进制、禁用校验或导入非必要根证书。

### 5.2 Opcode 与包结构：P3

- 分离消息编号和数据包布局。参考核心中的 ClassicOpcodes 是现代 TrinityCore 语义映射，不等于旧 AzerothCore opcode 值，也不能直接认为 71542 的编号对 71619 有效。
- 一次只迁移一个可观察流程所需的请求/响应：连接认证、Realm、角色列表、角色创建、登录世界。每一个 opcode 必须有 build-specific 证据、方向、连接类型、最短合法长度、可选字段与状态机条件。
- 现代数据包的长度、头部、加密/压缩、位字段、字符串长度、GUID、字段顺序都必须独立验证。遇到无法确认的消息停止该流程并记录证据，不随意构造固定回复。
- UpdateFields、对象创建/销毁、移动序列等单独验证。先保证人物和附近少量对象正确出现，再增加其他字段，避免旧版 64 位 GUID/更新位掩码被误用。

协议证据表（首期维护，无未知编号猜测）：

| 流程 | 71619 编号与布局 | 当前状态 |
|---|---|---|
| 现代登录 / Realm | 未确认 | 待验证 |
| 世界认证 | 未确认 | 待验证 |
| 角色枚举 | 未确认 | 待验证 |
| 角色创建 | 未确认 | 待验证 |
| 玩家登录与更新字段 | 未确认 | 待验证 |
| 移动与断线重连 | 未确认 | 待验证 |

每行验证后补充明确的文件位置、参考提交、测试记录及必要的负向测试。只使用经授权的本地测试流量，避免采集真实玩家账号、认证票据等敏感信息。

## 6. 服务端业务与数据库

### 6.1 角色到世界的最小垂直流程：P4

1. 账号认证完成后枚举当前账号角色，验证所有权与 Realm 一致性。
2. 使用实际客户端允许的种族、职业、外观创建角色，禁止重复名与不合法组合，写入同一数据库事务。
3. 从已验证的出生位置加载角色，发送现代登录完成及对象状态；建立地图实例和网格活动。
4. 发送必要的自身角色、附近 NPC、GameObject 及地形相关数据；验证客户端可正常观察。
5. 支持基础行走与朝向，服务端正确保存位置；未认证、非本账号、非法位置的请求不能改变状态。
6. 正常退出、掉线并重新登录，读取同一状态；无崩溃、断线死循环、幽灵对象或重复角色。

不能以角色列表出现或成功收到 TCP 包作为“可以进入游戏”的完成标准。

### 6.2 SQL 演进

- 保留现有 `auth / characters / world` 三数据库及自动迁移流程。确有需要再引入 hotfix 数据库或表。
- 新增字段与索引从实际业务读写路径推导，保留现有数据，按 schema 版本逐步迁移。
- 旧基线数据不可整库覆盖；现有历史 SQL 不随意修改。新的待合并变更进入 `data/sql/updates/pending_db_*/`，清楚记录正向迁移、备份与回滚方案。
- 所有试验使用隔离的测试数据库，不连接生产库，变更前留恢复点。保存角色、物品、货币等多个状态必须原子化。
- 参考项目的 VMaNGOS/TrinityCore 内容与 AC 表结构可能不同，引用数据须标明原始来源、映射规则及许可；不直接导入不兼容的全库或客户端专有资源到公共仓库。

### 6.3 完整玩法逐步迁移：P5

优先顺序：移动、可见性、NPC 互动、背包与装备、法术/战斗、任务、掉落/商人、组队、副本、社交、PvP。每组系统先跑通一个实际游戏案例再扩展，不引入 bots、商城、跨服等未请求功能。涉及具体 Forever 玩法差异时以可核实数据和测试为依据，不假设 WotLK 的职业、数值和等级机制相同。

## 7. 里程碑与验收门槛

| 阶段 | 交付物 | 必须达成的验收 | 状态 |
|---|---|---|---|
| P0 精确客户端定位 | preflight、CASC 读取探针 | 真实 71619；配置哈希验证；本地 Map.db2 可读 | 通过（真实 CASC / Map.db2 WDC5 文件头） |
| P1 现代数据层 | DB2 读取与必要映射；单图提取 | 真实 WDC 布局核验；出生图数据加载、地形/碰撞/寻路正确 | 进行中（Map.db2 75/81 记录及实际起始地图地形高度已核验） |
| P2 登录认证 | 现代登录服务、Realm 查询、会话管理 | 本地测试账号成功认证；异常会话拒绝；客户端显示 realm | 进行中（P2-B1 RPC envelope，待 TLS/认证集成） |
| P3 世界通信 | framing、codec、opcode、GUID、UpdateFields | 目标 build 世界连接通过；角色列表读取 | 未开始 |
| P4 最小可玩 | 角色创建、地图进入、移动和持久化 | 真实客户端创建角色、进入起始地图且可移动及重连 | 未开始 |
| P5 玩法完整度 | 按领域迁移与回归 | 逐系统明确案例通过；不把未验证功能标注为已支持 | 未开始 |

依赖顺序：P0 → P1；P2/P3 在拿到确切版本协议证据后可推进，但 P4 必须依赖 P1、P2、P3 已验收。P4 是首个可玩版本的最低门槛，P5 解决完整游戏体验。

## 8. 测试及质量规则

| 层次 | 用例 | 通过标准 |
|---|---|---|
| 预检 | 正确、不同 build、缺归档索引、篡改配置 | 正例通过，负例明确失败 |
| 数据 | WDC 头、布局、截断、未知字段、地图样本 | 不越界、不吞数据、不把缺失当成功 |
| 协议 | 正确/截断/未知 opcode、位字段、GUID、连接状态 | 解码编码可重复；非法消息不触发业务 |
| 认证 | 正确与错误测试账号、过期与重复会话 | 只有有效会话进入世界 |
| 持久化 | 创建失败回滚、位置保存、正常断线与重连 | 事务一致、无重复数据 |
| 游戏 | 登录、对象显示、起始图移动 | 真实 71619 客户端完成垂直流程 |
| 回归 | 已存在的核心功能及原基线工具 | 未迁移部分不因全局替换被破坏 |

默认先运行小型、低成本的单元检查。完整 CMake 配置、编译以及真实服务栈测试应得到明确授权后再执行；遵循仓库 AGENTS.md 的构建规则，不能用测试通过替代真实客户端验证。每个里程碑记录版本、开始/结束条件、结果和未验证项。日志中不要包含认证密钥或玩家私人数据。

## 9. 工程组织与提交

- 直接在 `main` 开发，原基线提交保留。每项修改小步实施、清楚提交，未经要求不重写历史。
- 注意用户规定：**功能开发前先完成或更新 docs/ 中对应的详细开发文档**。发现新的协议或数据证据时先更新设计、验证矩阵，再修改代码；重要偏差需明确记录。
- 不为未来需求盲目增加抽象、依赖或大量重写。复用现有核心机制和成熟库，代码与验证配套。
- Angular 提交规范 + Gitmoji，emoji 在冒号后，标题英文；正文中英双语。例：

```text
feat(protocol): ✨ add verified modern character enumeration

Implement the character enumeration flow for build 71619.
Validate the authenticated account and response layout.

实现 71619 版本的角色枚举流程。
校验已认证账号及响应布局。
```

- 保留上游作者与许可证，迁移上游代码须核实原始提交和作者署名，遵守项目许可与 AGENTS.md。不要将探针快照、提取出的游戏数据、数据库备份、凭据或本机配置提交到 Git。
- 公共 README、CMake 项目名和对外产品标识使用 AzerothForever。上游署名、许可证、版权头及重要内部兼容标识（例如 `Acore::`、配置键、已有数据库名）不因品牌更名而无差别替换。

## 10. 风险与决策

| 风险 | 处理 |
|---|---|
| 参考核心 71542 与目标 71619 有差异 | build 严格校验；新编号/布局必须验证后加入 |
| WotLK 与 Forever 游戏数据语义不同 | 单个业务域迁移；显式数据映射与验证 |
| 现代 GUID、更新字段、帧结构影响范围大 | 先最小玩家登录垂直切片，避免全局重构 |
| 地图格式及寻路不兼容 | 单图提取并实际验证再全量生成 |
| 现代认证与证书不匹配 | 使用合规本地测试环境；不削弱认证和证书检查 |
| SQL 结构与外部库差异 | 对照现有 schema、隔离测试、备份及有界迁移 |
| 项目规模过大 | 用 P0-P5 可复现验收推进，每阶段明确已完成/未完成 |
| 参考代码许可及来源 | 保留 copyright、原作者署名、原始提交与资源来源 |

## 11. 参考资料与可核实来源

- 上游基线：[AzerothCore](https://github.com/azerothcore/azerothcore-wotlk)。
- 用户指定参考：[Karrz1/Karrz-playerbots-wow-forever](https://github.com/Karrz1/Karrz-playerbots-wow-forever)。
- 实际参考源码：[ForeverCore @ 719197e](https://github.com/Karrz1/ForeverCore/tree/719197e82751d95831b72f6cc01f2d2ee14f907c)，基于 TrinityCore，默认不纳入 bots。
- [参考接受 71542 的提交](https://github.com/Karrz1/ForeverCore/commit/f065b0df797349ac82314c88b3902a3be3a6dd1e)。
- [参考现代认证入口](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/bnetserver/Main.cpp)、[WorldSocket](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/WorldSocket.cpp)、[ClassicOpcodes](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Protocol/ClassicOpcodes.h)。
- [参考 DB2 Metadata](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h)、[map extractor](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/map_extractor/System.cpp)。
- [CascLib 固定版本](https://github.com/ladislav-zezula/CascLib/tree/52f2edcfad3bf8ba5d88154ae6a1b79348fbe779)，MIT 许可证。

以上参考是设计依据，不是目标构建已兼容的证据。开发验证以本机 71619 的可重复结果为准。

## 12. 当前进度 / 下一步

- [x] Git 基线建立并推送。
- [x] 客户端真实 build 与 CASC 配置哈希核验。
- [x] 数据预检工具与四项独立测试（本地探索提交 `55ca7ea`）。
- [x] 制定本文作为项目开发文档。
- [x] 独立 CASC 探针编译通过，已读取真实 Map.db2 文件头和大小（WDC5，9,925 字节），正负向检查通过。
- [x] P1-A/B：验证真实 Map.db2 WDC5 布局，解析 75 条可读记录并定位地图 0/1 的 WDT；6 条加密记录未读取。
- [x] P1-M：实际 WDT→ADT 根文件、256 MCNK、37,120 高度点与出生点 83.5309 地形高度核验。
- [x] P1-C：AreaTable 1375/1421、ChrRaces 58/58、ChrClasses 9/9、LiquidType 57/57、LiquidMaterial 4+1 条校验，区域/种族/职业/液体样本关联核验。
- [x] P1-M2：真实 LVF0 水域、可无损 holes、MAPS v9 隔离产物 200,540 字节生成，并独立读回高度/区域/水域/洞穴。
- [x] P1-V：真实 ADT FileDataID、M2 碰撞网格与 WMO group/BSP 样本核验；VMAP048 raw M2 实际产物生成、独立格式读回。
- [x] P1-V3：实际 M2 单实例通过原生 vmap4_assembler，生成并独立校验 `.vmo/.vmtree/.vmtile`。
- [x] P1-V4：tile (32,48) 全量 785 M2 实例、76 模型核验，454 碰撞实例和 51 模型原生装配及读回。
- [x] P1-V5：8 个 WMO root、327/327 base group 核验，301 个现代 MPY2 group，1,050,165 唯一 BSP 三角形。
- [x] P1-V6：两个无液体单 group WMO 真实 raw/实例原生装配，1,556 BSP 三角形及顶点读回。
- [x] P1-V7A：WMO 108104 的 4,514 BSP 面、20 高度、12 格 MLIQ flags 原生装配且精确读回。
- [x] P1-V7B：实际内嵌 6,430 选中实例、328 种 M2、4,007 碰撞实例全部核验。
- [x] P1-V7C：可选原生 CASC/G3D 构建；107202 的 2 个实际内嵌 M2 父子变换、原生装配及读回。
- [x] P1-V7D：107202 真正父 WMO、2 个嵌入 M2（3 个实例/2 模型）混合装配与精确读回。
- [x] P1-V7E：110750 的 10 个 WMO group 与 64 个真实内嵌碰撞实例原生联合装配，精确读回。
- [x] P1-V7F1：111538 与 7556033 的 24 个实际组、156 个碰撞子实例逐组原生装配；0x10 游戏语义仍未验收。
- [x] P1-V7F2A：7962574 的实际 273 输出组、16 skip、1 split、2 非视觉 MLIQ 与 3,785 碰撞子实例核验。
- [x] P1-V7F2B：最后大型 7962574 的 273 group、3,786 实例、955,905 WMO 面、split 善后及两种液体原生读回。
- [x] P1-V8：统一实际 4,469 碰撞实例、230 模型、311 WMO 组与 3 份液体，完整测试 tile 原生装配与精确读回。
- [x] P1-V9A：核心原生 GridTerrainData 与 VMAP 实际加载，4,469 实例、地形、水面、洞、碰撞、视线和 WMO 液体变换均通过。
- [x] P1-V9B：原生 MMAP generator 与 MMapMgr/Detour 验证通过；5,442 polygon、5,078 ground polygon，真实起始点附近路径到达。
- [ ] P1 后续：现代运行时 DB2 数据接入、全图 MAPS/VMAP/MMAP 产物及必要角色创建数据。
- [ ] 按 P0-P5 进行后续实现，逐项更新验收记录。

首期工作尚未支持目标客户端登录或进入世界；必须达到 P4 验收后方可称为初步兼容。

### P2 当前验收

- [x] P2-A1：本机 MySQL 8.4.13 SDK、完整服务端 CMake 配置、legacy authserver 与完整 worldserver Win64 静态 Release 编译及 --version 验收成功（未连接数据库）。
- [x] P2-B1：现代 BNet RPC envelope 的 wire、边界、分片、合包和异常输入原生单元测试通过。
- [x] P2-B2A：现代 TLS transport 真实 localhost 回环、证书验证、分片/合包、超时与异常关闭 2/2 通过。
- [x] P2-B2B1：目标 71619 的 uint32 身份 gate，拒绝旧/截断/错误程序平台地区；未接入真实 Logon。
- [ ] P2-B2B2：维护中的 protobuf、Connect/RPC schema、实际 modern 服务入口。
- [x] P2-C1：现代 SRP2 v2/SHA256 原生密码证明、独立向量、随机性及无效证明/重放拒绝；4/4 回归通过。
- [x] P2-C2A：本地短期票据随机发行、digest 存储、账号绑定、过期/撤销/并发单次消费，5/5 回归通过。
- [x] P2-C2B：真实随机现代 SRP2 本地账号证明到一次性票据，独立客户端计算、异常与并发安全；6/6 回归通过。
- [x] P2-C2C1：真实本地登录 JSON router、SRP 证明及账号列表 wire、严格输入/限流，7/7 回归通过。
- [x] P2-C2C2：真实可信证书 TLS HTTP 随机 SRP→ticket→game accounts 回环及证书/超限/超时拒绝；8/8 通过。
- [x] P2-B2C1：BNet TLS 有界双帧通知/应答、明确合法 ACK 无回包、整批原子拒绝；8/8 回归通过。
- [x] P2-C2D：现代本地账号/授权映射/票据 additive migration，独立 MySQL 8.4.13 安全共享内存事务实测成功；生产 DB adapter 待接入。
- [x] P2-C2E：现代认证 MySQL C++ repository、prepared 查询、持久化票据与跨连接一次性消费；独立 MySQL 8.4.13 实测，完整协议回归 9/9。
- [ ] P2-C～E：现代账号、Realm、会话与实际客户端认证。

- [x] P3-A1：独立现代 World V2 greeting 与有界 16-byte 帧解析、明文/密文强制区分，Windows 原生测试及完整 10/10 协议回归通过；未验证真实 71619 world 会话。
- [x] P3-A2：独立现代 World AES-256-GCM 单方向 record cipher，合成密钥独立向量、计数器、防重放、篡改、长度边界共 11/11 协议回归；真实认证状态机尚未接入。
- [x] P2-B2C2：官方 Protobuf 33.4.0 SDK 实编，Connect/KeepAlive 及真实 TLS 回环 2/2 专项通过；未验证真实 71619 客户端。
- [x] P2-C3：真实 BNet v2 TLS + HTTPS SRP2 挑战、一次性票据、LogonComplete 与拒绝回放，官方 Protobuf 33.4 生成与 Win64 Release 实测，14/14 全量回归；下一步 P2-F 独立服务入口。
- [x] P2-F1a：有界认证 worker、BNet/HTTPS 异步 dispatch、纯配置校验；真实 TLS 满载拒绝、排队超时和取消无回调，15/15 回归及 3/3 专项通过。独立服务尚未启动。
- [x] P2-F1b/F2：独立 bnetserver 真实子进程 + 两条可信回环 TLS + 隔离最小权限 MySQL 8.4，动态 SRP2 与持久化票据消费并拒绝重放，错/缺配置与身份、端口冲突失败、优雅退出；16/16 全量、最终专项 1/1 通过。正式客户端未登录。
- [x] P2-D2a：本地目标 71619 Cfg_SuperDistrict 8/8 全读，Layout 71CA0374，确认 ContentSet 136 对应两个 district；合成 WDC5 回归 1/1，禁止参考版本映射回退。
- [x] P2-D1：现代 GameUtilities v2 typed wire、strict 71619 client info 与账号 region 选择、显式离线 catalog、标准 zlib JSON、拒绝未验证 World join；实际 TLS 回环及 MySQL 进程专项 3/3、全量 17/17。
- [x] P2-D2b：实际 71619 cfg/rules/category 与 SuperDistrict pair 校验，增量只读持久化 Realm 目录、双独立进程空/离线目录和授权 region 过滤实测，专项3/3及完整17/17通过。
- [x] P3-C1：严格 AuthChallenge/AuthSession payload、必须注入合法 verifier、实际合成 HMAC/Ed25519 验签、单次 ACK/双向 AES-GCM gate，18/18 回归；无真实客户端登录与 WorldJoin 许可。
- [x] P3-C2：真实 localhost World TCP 分片/合包、合成 proof 与签名、ACK 后 AES-GCM 分派、重放/篡改/worker 饱和/取消/超时拒绝；19/19，全量及最终负面专项通过，不启用正式 World 入口。
- [x] P3-C3a：隔离 MySQL World grant 摘要、30秒、账号与 Realm/variant 绑定，禁用/封禁/锁定/过期/错误 expected 拒绝、两独立连接恰好一次、撤销和级联；19/19 全回归。正式 RealmJoin 未启用。
- [x] P1-B1：真实 71619 Map.db2 75/81 可读，69/73 WDT 可读、3322 present/root tile refs、21 空 terrain WDT；2/2原生回归及 Map0 (32,48) 实测保持，无原始资产导出。

- [x] P1-B2b：本地小批 4 个新 MAPS 图块、断点恢复及实际无液体图块原生三方校验；C++ 2/2、Python 6/6。未完成全图。
- [x] P3-C3b：隔离 MySQL 双连接 durable grant→合成 proof→真实 TCP gate→签名 ACK/GCM，竞争唯一成功、错误 proof 不消费和重放拒绝；19/19 全量回归。真实客户端 trust 和上线仍未验证。

- [x] P4-A1：71619 ChrRaces/ChrClasses/CharBaseInfo 58/9/56 完整目录及引用验证；未开放创建。
- [x] P4-B1：候选现代 packed GUID、角色创建/列表请求、不可用列表、玩家登录报文结构及错误边界，20/20 回归。真实 71619 opcode/正式信任/角色服务仍待验证。

- [x] P4-A2/A3/A4：实际资格、外观四表和独立条件/可见性/开局装备目录关联验证。10449/10449 choice 关联，496 普通条件 ID 与 4 可见性 ID 引用一致；114/123 开局组可读，846/846 item 引用可读组。9 加密 loadout、26 race/model sex 差异与实际权限仍不推断。

- [x] P4-B2/B3：ACK 后已认证账号/Realm 身份精确交接、真实隔离 MySQL 四字段只读角色元数据范围筛选与防越权，20/20 全量协议回归；尚未开启正式角色列表报文和客户端登录。

- [x] P4-B4：真实合成持久授权→ACK/GCM→有界非 IO 工作线程→独立只读账号列表→加密回复，容量、超时、额外账号字段及重放均拒绝，20/20。测试专用 opcode/result，不宣称正式客户端通关。

- [x] P4-B5：完整本地候选 roster 成功报文，30/691 bytes 独立 golden 向量，22/22 回归；正式 profile 和完整持久角色快照仍未验证。
- [x] P4-A5：旧项目位置与真实 71619 候选组合交叉核验，56中40有旧位置、16缺失，8点实际源 ADT 核对，7近地形/1差16.883（不自动修复），不是实际出生授权。

- [x] P1-B3/B4：针对开局图块验证两张原生 MAPS；两张多层严格拒绝，完成真实多层覆盖与异类型拓扑证据。
- [x] P1-B5/B6：172 层真实 LVF0 侧车保留所有高度/depth/coverage/属性，严格读回与 9 个实际查询点独立几何验证；C++ 2/2、Python 4/4，未进入生产查询。

- [x] P5-A1：候选世界初始化 24 bytes、基础移动 54/63/75 bytes 独立 Python 对照，严格拒绝未知权限 flags 和未支持可选结构；全协议 24/24。未建立正式客户端移动、地图进入或授权。

- [x] P5-B1：独立位置表与严格角色 scope/GUID 只读持久化查询，真实隔离 MySQL 同 GUID 跨 realm 分离、stale owner/缺失拒绝、24-byte candidate 值校验；全协议 24/24，未授予正式进世界权限。

- [x] P5-B2：精确身份/角色候选位置与 ADT/native MAPS 双重核验；8 个真实候选点 5 个几何匹配、3 个证据不足（1 个源高度差大），全协议 25/25、CASC Python 28/28；不等同游戏入场授权。

- [x] P5-B3：真实 pilot 精确开局点 native MAPS/VMAP/MMAP 核验，地表83.530838、静态射线无命中、竖直 LoS clear、ground nearest 距0.247612；其余7点无完整证据，CASC 2/2、Python30/30、候选专项1/1，未授予进入世界权限。

- [x] P1-C1：三张实际开局图块对象/根头有界清单通过，15 roots base group 引用完整；Map1(32,37) 330 M2、5 roots/7 groups/205 defs 优先，Map0(31,43) 742 M2、2 roots/19 groups/506 defs；C++ 2/2、Python33/33，未生成新 VMAP。

- [x] P1-C2：Map1(32,37) 实际有界碰撞预检 1,332,764 bytes，282/330 直接、28/62 选中嵌入有碰撞，5 roots/7 dry groups/126模型；2 roots 声明与实际定义计数短缺，明确阻塞导出，C++2/2 Python36/36。

- [x] P1-C3：113164/113169 声明131/74、实际130/71；全部 MODS 与实际保留组引用闭合，选中27/35逐索引独立对账，5根均闭合但旧预检仍阻塞2父；CASC2/2 Python39/39，无资产导出。

- [x] P1-C4：闭合证据限定 Map1(32,37) 真实 raw 315实例（282直接+5 WMO+28嵌入）、88模型、9145唯一三角形，独立 source/registry/mesh 读回一致；输出192416 bytes，拒绝覆盖/异图块/非G3D模式，CASC2/2 Python41/41。仅本地 raw，native VMAP/MMAP待核验。

- [x] P1-C5：Map1(32,37) 原生 VMAP 315 实例/88 模型，MMAP 单 tile；race6 真实点 area221 高度52.9968452、静态无命中、竖直 LoS clear、ground nearest 距0.325870514。2/8 点具有完整局部几何证据，CASC2/2、Python42/42、入口候选1/1、原 pilot 完整回归通过；未授权入场。

- [x] P1-C6：Map0(31,43) 真实碰撞预检 3,575,710 bytes、685/742 直接碰撞、298/464 选中嵌入、19 dry groups、183 读取模型。两 root 引用闭合；113862 声明434/实际392，42 不补造，原 plan 仍阻塞1父项；CASC2/2 Python42/42，未导出。

- [x] P1-C7：Map0(31,43) 有界真实 raw 985 实例（685 direct/2 WMO/298 embedded）129 模型、36601 唯一三角形、701249 bytes；独立验证原 42 缺失不重建，第二图块 hash 不变，错误/覆盖/普通模式拒绝；CASC2/2 Python43/43。下一步第三原生 VMAP/MMAP。

- [x] P1-C8：Map0(31,43) 原生 VMAP 985 实例/129 模型，MMAP 单 tile，3 条 race3/race7 真实候选（2 XYZ）地面投影距离0.488495/0.252716，静态无命中、竖直 LoS clear；8 候选5具完整局部几何证据，CASC2/2 Python44/44 入口1/1 原 pilot 回归。未授权入场。

- [x] P1-D1：两个多层图块真实开局点 MLQ2 精确覆盖为空（cell167/47），原 pilot 点为空，旧9点不同层回归仍通过；独立第三条 Map0(28,28) source-only height138.553 与旧 z121.67 差16.883，无 MAPS/MLQ2。CASC2/2 Python46/46，3/8 几何仍 unavailable，不丢弃其他液层或搬迁角色。

- [x] P1-D2：两个多层图块真实碰撞预检 1(30,12) 542direct/434collision、635selected/181collision、4 wet groups/1父阻塞；1(39,33)574direct/425collision、129selected/108collision、24 dry groups、root110985 缺12但引用闭合、1父阻塞、共享 root107915 三 placements。另0(28,28)642direct/5roots/27groups inventory only。CASC2/2 Python49/49，无导出。

- [x] P1-D3a：独立 MTR2 现代地形组合格式核心采集/严格序列化/读回/采样，合成保留256 cell/37120高度、完整洞位、32位area、MFBO、MLQ2全部液层，旧 MAPS 限制不变；普通/native Release、CASC2/2 Python49/49 style通过，待真实导出。

- [x] P1-D3b：真实 1(30,12) MTR2 159623 bytes（15液层）、1(39,33) 205658 bytes（114液层、2高分辨率洞cell），各256/37120 cell/heights；MLQ2 原字节完全保留，6真实 C++/Python/source 查询含双层 overlap、不同 type、真实 hole 匹配。普通/native Release，CASC2/2 Python51/51 style通过，原旧 MAPS 严格拒绝。尚缺两图块 VMAP/MMAP。

- [x] P1-D4a：真实 Map1(39,33) raw 544 实例/162 模型/32825 三角形、611793 bytes，root107915共享3独立实例、root110985缺12不补造，原 plan blocker不变，独立源读回/原第二第三/MTR2 hash 不变；CASC2/2 Python52/52，待 native VMAP（不降级 MAPS）。

- [x] P1-D4b：Map1(39,33) native VMAP 544实例/162模型、164 files/1405905 bytes；真实 MTR2+VMAP 候选 height38.7179413/area363/hole false/0液层、静态无命中与竖直LoS clear，nav_status=unavailable。CASC2/2 Python54/54 入口1/1，未生成旧MAPS/MMAP；完整局部几何仍5/8。

- [x] P1-D5：两真实 MTR2 的完整 Recast-frame 几何独立指纹相符；各37120 ground verts，65536/65456 ground triangles（20真实洞square减少80面）；15/114独立液层、1215/9234液体顶点、708/11184液面三角，全保留type1319/1240/1250，未分类。CASC2/2 Python56/56 普通/native Release style与6点回归通过，未生成MMAP。

- [x] P1-D6：第四真实 MTR2+VMAP 不经旧 MAPS 生成隔离现代 MMAP，65456ground/11184liquid 原输入、112022 combined solid tris；1tile/5990poly/5150ground/840water。真实候选投影距0.198730469，5m实验目标1poly/2point完整路径；源/头/路独立校验，CASC2/2 Python58/58 入口1/1 原pilot/三模式回归。局部几何证据6/8，未授权入场。

- [x] P1-D7a：第五图块 Map1(30,12) WMO root111098 的 4 个湿组全来自 uniform MLIQ 湿码0，150湿格/56干格/265高度，候选 type13、Material1/Flags1/LVF0/SoundBank0，451/451实际定义引用覆盖；源951572 bytes。独立真实验证、错误图块拒绝、CASC2/2、Python60/60、普通/native Release、style通过；仍未导出 VMAP/MMAP，无场景准入。

- [x] P1-D7b：第五图块实验性 raw collision 实际617实例（434 direct、2 WMO、181 embedded）、95模型/38258三角面/97文件685508 bytes，真实源2871992 bytes；四 wet LIQU 全高度/flag/头指纹独立匹配，451+184定义两根闭合；普通/native Release、CASC2/2、Python62/62、style、第二/三/四 raw 全回归、3负例通过。源 MTR2 hash 不变；仍未生成 native VMAP/MMAP。

- [x] P1-D7c：第五图块 native VMAP 实际617实例/95模型/97文件1605041 bytes，四组 LIQU byte-match、实际湿格局部/世界液面与干格拒绝核验。MTR2候选1326.40686/area188/0液层/静态无hit/LoS clear；nav unavailable。CASC2/2、Python64/64、协议1/1、native Release、style、前三/第四及完整 pilot回归通过。7/8候选静态几何，6/8局部寻路；无真实入场。

- [x] P1-D7d：第五现代 MMAP 实际65536地面/708 terrain+300 WMO液体三角面、130008 combined solid tris；native Detour 5671poly（5610ground/61water）、9709verts；候选投影0.727661133m、5m真实目标完整1poly/2point路径、四WMO液面复核、独立源/文件头/hash检查。CASC2/2、Python65/65、协议1/1、native Release/style、原第四/前三/pilot回归。7/8候选完成实验性地面/静态/局部寻路，race5源高度不匹配未闭合，仍无真实登录或入场。

- [x] P1-D8a：race5第六图块地表138.553比保存121.67高16.883，真实 parent85944/root110650、局部组110655/逻辑1490 AABB唯一包含保存点；组2650顶点/3034 BSP面，支持地下 WMO 假设但未证实脚下 floor。27 groups全干、598实际定义引用与set并集全闭合，root106695缺20、set0空，保留1 plan blocker；不补造定义。源 plan 2705782 bytes、370 direct+5 WMO+104 embedded预计479实例；普通/native Release、CASC2/2、Python67/67、style、第五raw回归、错误图块拒绝。未改坐标、未导出、无入场授权。

- [x] P1-D8b：第六 raw 479实例（370 direct、5 WMO、104 embedded）64模型/34659三角面/66文件693165B，实际source2705782B；所有父变换/27组逻辑ID/BSP/AABB及引用精确匹配，106695 actual118、selected0。原始组三角面1694/2879 Z121.670416348（与保存Z差0.000418m）、2431 Z128.306157695，支持真实地下层结构。仍待实际 native tree floor/ceiling/LoS/LocationInfo；CASC2/2、Python69/69、普通/native、style、第四第五raw以及3负例通过。

- [x] P1-D8c：第六 native VMAP 实际479实例/64模型/66文件1528587 bytes，整树、父与逻辑组1490原生 down/floor/LocationInfo 均121.670418、上射线128.306152、净空6.63573456m、LoS clear，真实地下地面与保存点差0.00042m。现代地表高16.883m不改变保存点。8/8候选实验性静态几何、7/8局部寻路；CASC2/2、Python71/71、协议1/1、native Release/style、过去图块/完整 pilot 及错误候选负例通过。未授权入场，待干 MTR2 与地下 MMAP。

- [x] P1-D8d：第六干 MTR2 实际152616B SHA08ab5d581aac6314a202502e7edf6de1cedb8d8d5057278b1225ac1d0a31b562，256cell/37120heights、3真实 highres cell 24孔格，0液层/0液区段；独立 mesh65440地面三角面/37120vertices/FNV11822410543714083285，真实三孔与源一致。干源非空限制已修复但 standalone MLQ2 和湿图块严格不变；CASC2/2、Python72/72、协议1/1、普通/native Release/style、湿 MTR2/mesh 及地下 native回归。待第六实际 MMAP，未授权入场。

- [x] P1-D8e：第六地下现代 MMAP 实际65440 ground/0 liquid/116209 combined solid tris；Detour4938poly均ground、8138verts。地下候选最近地面距原生floor0.023918m，真实5m目标同root712/group1490（floor120.718849）投影0.160461m，完整3poly/2point路径；独立源/raw/native/hash/文件头与负例均通过。CASC2/2、Python74/74、协议1/1、native Release/style、前三+第四第五与完整pilot回归。六图块8/8实验性本地地面/静态/局部寻路通过；全图/真实登录/正式场景授权未完成，P5-B3继续候选证据整合。
- [x] P5-B3 局部几何候选整合：六图块八记录真实取证 8/8 CandidateLocalGeometryMatch（7 地表、1 地下），绑定身份/GUID/XYZO/revision；源与 native WMO floor/ceiling 及 ground 投影严格独立验证，旧五条只取近邻、现代三条有 5m 局部路径。专项 1/1、CASC 2/2、Python 74/74、style 通过；不授权实际入场。详见 P5-WORLD-LOCAL-GEOMETRY.md。
- [x] P5-C1：隔离现代角色候选状态机绑定 owner/GUID/XYZO/revision 与独立局部几何，24-byte 初始化、ActiveMover 和 54-byte 观察顺序严格核验；移动/转向位置变化仅待证据，不授予权威运动。专项 4/4、非数据库协议 25/25、style 通过。详见 P5-WORLD-CANDIDATE-STATE.md。
- [x] P5-D1：71619 本地 CreatureDisplayInfo 14213/14239（26 加密未读）；CreatureModelData 1175+24 copy，文件引用关系 14209 正值、4 零值，P4 127/127 外观链接为正值；GO 3251+20 copy、11 加密未读、3250 正 FileDataID、65 正 creature 显示链接。合计 4041 个唯一候选文件引用，实际文件头未验证。CASC 2/2、Python 78/78、style 通过。详见 P5-NPC-OBJECT-DISPLAY.md。
- [x] P5-D2：真实 4041 个唯一模型/GO 引用严格本地最多12字节前缀检查：3914 MD21、65 WMO v17、21 加密不可读、41 本地未找到；NPC display 14168 MD21、27加密、14未找到、4零；角色外观125/127 MD21、2未找到。普通/native Release，CASC2/2、native terrain1/1、Python81/81、style通过。非完整渲染或可见性授权，详见 P5-DISPLAY-ASSET-HEADERS.md。
- [x] P5-D3：实际八出生点六图块与 71619 显示/4041 文件头重验；只读旧版四 SQL 表，
  同地图/图块 60m 三维去重 274 NPC、239 GO；NPC 310 候选显示链接 112 MD21/198 未解析，
  GO 22 MD21/217 未解析。Python 85/85、CASC2/2、style 通过。非真实 spawn 或可见性授权；
  详见 P5-LOCAL-SPAWN-CANDIDATES.md。
- [x] P5-D4a：真实 513 旧版实体位置（243 唯一 XY）源 ADT、native MAPS/MTR2 与独立解析一致；
  333 近地表、177 高于地表、3 低于地表，0 地表洞/不一致。地下候选附近 8/9 NPC 近地表，
  仍需独立位置层级与视线证据。CASC2/2、native terrain1/1、Python88/88、style 通过。
  详见 P5-ENTITY-SURFACE-EVIDENCE.md。
- [x] P5-D4b：真实八出生点六 VMAP 513 唯一实体 / 675 起点实体组合；633 静态无阻挡、
  42 阻挡，19 下射、22 上射、21 WMO location，4 垂直阻挡；去重 476 只无阻挡、36 只阻挡、1 混合。
  地下独立 raw 组 1 条下射与 location 一致；CASC2/2、native terrain1/1、Python90/90、style 通过。
  仅静态实验，非真实可见或生成确认；详见 P5-ENTITY-STATIC-EVIDENCE.md。

- [x] P5-D4c：513 实体 / 675 起点组合、533 个去重实际地表采样，source/native/独立插值一致；
  四三角射线分段 649 高于地面、1 低于、24 穿越、1 不确定；633 静态无阻挡中 13 穿越地表，
  两者同时满足地表上方与静态无阻挡仅 618 组。CASC2/2、native terrain1/1、Python93/93、style 通过。
  详见 P5-ENTITY-TERRAIN-EVIDENCE.md；不代表真实客户端可见性或实体授权。

- [x] P5-D5a：离线 ModernWorldCandidateState 实体候选批次契约；完整 scope/revision/起点/图块与
  逐条实体绑定，512 条、60m、重复/非有限/错误身份拒绝；地形、静态、地下、文件头缺证据分支。
  实际 D4c 聚合分类交叉复核 55 受阻、1 地下、1 未知、618 地表上方且静态无阻挡（display 未逐条验证）。
  非 DB 协议 CTest25/25、Python93/93、style 通过，详见 P5-ENTITY-CANDIDATE-SCOPE.md。
- [x] P5-D5b：实际 675 组逐条 Python/C++ 候选分类相同，55 局部受阻、1 地下、1 不确定、
  559 显示待确认、59 单一 MD21 文件头及局部无遮挡证据。535 显示 ID 目录未解析、45 模型不唯一、
  95 组单一 MD21；非 DB 协议26/26、Python95/95、style通过。详见 P5-ENTITY-CANDIDATE-ADAPTER.md。
  尚未验证真实跨版本显示语义、客户端可见性或实体生成。

- [x] P5-D6a：71619 Creature 180 可读及 copy、186 正值显示槽（175 MD21、11 加密），
  274 NPC 对应 86 个旧非零模板，全不在当前可读 Creature；未生成跨版本映射。
  GameObjects 1526/1526 inline ID 记录读取成功，布局关系/坐标仍待 D6b。
  普通 CASC2/2、native terrain1/1、Python98/98、style 通过，详见 P5-MODERN-CREATURE-DISPLAY-SOURCE.md。

- [x] P5-D6b：GameObjects 1526 实际记录 OwnerID 关系与 inline 全一致，1524 MD21/2 WMO 头；
  六验证图块6记录、八起点60m内2个/4组；239旧GO中2个唯一近邻（0.002469m、0.002485m），
  原始显示 ID 相同、MD21、phase 原值全零，不授予现代生成/可见性。普通CASC2/2、native terrain1/1、
  Python100/100、style通过。详见 P5-MODERN-GAMEOBJECT-SOURCE.md。

- [x] P5-D6c：四个验证图块中6条现代 GameObjects 地表源/native/独立一致（4近地、2地上）；
  两处唯一旧近邻地表类别一致；4组实际起点射线，13实际采样，现代/旧4/4分类一致，
  均静态无阻挡且地表上方。普通CASC2/2、native terrain1/1、Python102/102、style通过。
  详见 P5-MODERN-GAMEOBJECT-GEOMETRY.md；不证明动态、phase或实际服务器生成。

- [x] P5-C2a：保留保存位置及 scope，单独实验位置、最新 pending 序号/目标与完整两端地面、
  地形/静态视线、完整 Detour 路径证据绑定；同tile实验水平<=5m/垂直<=2m，证据一次性消费、
  旧实体 scope 失效；合成推进/回程及拒绝回归，非DB协议26/26、Python102/102、style通过。
  详见 P5-LOCAL-MOVEMENT-EVIDENCE.md，不表示真实客户端运动权限。
- [x] P5-C2b：三个已验证地表图块真实 5m 水平导航，9 处起终/中点三方地表一致，
  静态 clear/连续地形 above，Detour 3/3 完整 ground path（1 polygon/2点），独立长度5.001633、
  5.000707、5.006743m；5 非法 native 请求拒绝；CASC2/2、native1/1、协议26/26、
  Python104/104、style通过。详见 P5-LOCAL-NAVIGATION-PATH.md。
- [x] P5-C2c：真实三地表路径独立证据与合成观察输入 C++ 离线 state，3/3 推进；
  9/9变异证据拒绝、3/3重放拒绝、保存scope冻结及旧实体失效均3/3。
  非DB协议27/27、Python105/105、style通过；详见 P5-LOCAL-MOVEMENT-FIXTURE.md，不代表真实客户端移动。
- [x] P5-C2d：扩展1/32/37（2444 polys）与0/31/43（4504 polys）两地表MMAP，覆盖五图块7出生点记录；
  7/7实际5m路径与C++实验位置推进，21/21变异证据拒绝、7/7重放拒绝及旧scope失效。
  普通CASC2/2、native1/1、协议27/27、Python106/106、style通过。详见 P5-LOCAL-MOVEMENT-SURFACE-COVERAGE.md。
- [x] P5-C2e：第八地下候选的原始/原生 WMO 支撑与局部导航证据独立绑定，不将地下误判地表阻塞。
  合成地下支撑及错误证据拒绝通过，非DB协议27/27、Python106/106；详见 P5-LOCAL-MOVEMENT-UNDERGROUND.md。
- [x] P5-C2f：地下实际原始/native 支撑、连续地形射线、完整 Detour 路径证据接入 C++ 实验状态。
  实测地下1/1推进、6/6变异拒绝；3 polygons/2 points、5.065991m，地形Below、静态clear；合计8/8局部路径。
  非DB协议27/27、Python106/106、CASC2/2/native1/1。下一阶段进入P6实际技能数据适配。

- [x] P6-A1：71619 SpellName 与 SpellEffect 可读记录、copy、关系及引用覆盖独立核验。
  SpellName32211可读ID（14993 copy），SpellEffect43186可读、父关系完整、效果组合无重复；
  32205独立父ID中11未命中可读名称，13效果记录未知，378正Trigger引用未知。Python108/108，CASC2/2。
  详见 P6-SPELL-CATALOG.md。
- [x] P6-A2：SkillLine/SkillLineAbility inline ID、父关系、职业/种族掩码原值及法术目录交集。
  SkillLine154/154；Ability7846/7855，7846父引用一致；6719法术名称/效果均可读，1127未命中；双槽掩码原值保留。
  普通/native CTest各2/2、Python110/110；详见 P6-SPELL-CATALOG.md。
- [x] P6-A3：只读旧出生技能与动作栏快照，按可验证现代起始职业/种族与技能目录核验候选交集。
  40组合/676技能全部命中；168动作栏法术中148名称与效果可读、20未知；8启动施法可读，2种族原始位未命中。
  Python113/113；不授予技能或施法，详见 P6-SPELL-CATALOG.md。
- [x] P6-B1：实际现代 Item/ItemSparse/ItemEffect/ItemXItemEffect 目录布局、可读关联及装备候选。
  Item31986、ItemClass17、ItemEffect12672、ItemXItemEffect12664，12633链接两侧可读；CategoryRaw 全部超参考宽度，保留原值。
  普通/native CTest各2/2、Python115/115；详见 P6-ITEM-CATALOG.md。
- [x] P6-B2a：实际 ItemSparse sparse WDC5 变长记录/offset-map、ID/copy、加密尾部只读验证。
  19327原始变长记录/54 copy，19381全部命中 Item；312..544 bytes、无间隙重叠，外部ID零差异，90加密未知。
  普通/native各2/2、Python116/116；详见 P6-ITEM-CATALOG.md。
- [x] P6-B2b：实际 ItemSparse 变长字符串、数值字段宽度与最低必要物品字段证据。
  19381变长字段全验证，5字符串+302数值+0..3零pad；InventoryType 19381/19381与Item一致，等级1..100。
  Python117/117，详见 P6-ITEM-CATALOG.md；原值不授权装备。
- [x] P6-B3：实际 CharacterLoadout/Item 846条与可读物品字段、效果、技能及职业/种族原值关系核验。
  846/846关联可读 Item/ItemSparse，52组385候选关系，56现代组合均有同职业候选且56组位命中/305未命中；
  仅保留原值，不选择发放。Python120/120，详见 P6-ITEM-CATALOG.md。
- [ ] P6-C1：实际现代 QuestV2/QuestV2CliTask/QuestObjective 等数据目录及可读引用、加密边界核验。
