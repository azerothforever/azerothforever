# P2-D2 — 目标 71619 Realm 配置数据证据

## 2026-12-24 本地只读发现

客户端预检确认 `wowf / cn / 1.60.1.71619`，实际配置哈希一致。使用已有固定 CascLib 只读 probe，不修改客户端、不导出原始 DB2/游戏资产。文件 ID 与字段布局依据公开 [WoWDBDefs manifest](https://github.com/wowdev/WoWDBDefs/blob/master/manifest.json) 和 [Cfg_SuperDistrict.dbd](https://github.com/wowdev/WoWDBDefs/blob/master/definitions/Cfg_SuperDistrict.dbd) 等定义，以实际目标表头为准。

| 表 | FileDataID | table hash | layout hash | 可读原始行 / copy | 加密不可读 |
|---|---:|---|---|---:|---:|
| Cfg_SuperDistrict | 7929271 | FFD9D676 | 71CA0374 | 8 / 0 | 0 |
| Cfg_Configs | 1080949 | 091F6599 | E7594137 | 4 / 10 | 0 |
| Cfg_Regions | 1082876 | A77E7F0D | 66694D4D | 249 / 0 | 0 |
| Cfg_Categories | 1068162 | C7ED797D | 8710BE94 | 90 / 10 | 0 |

各实际 probe 均退出 0，Map.db2 基线保持原有 75/81 可读、6 加密不可读（退出 3），不恢复缺失数据。Cfg_SuperDistrict 的公共 DBD 明确包含 **1.60.1.71619**，layout 71CA0374，外置 ID + 两个 32 位整数 ContentSetID 与未知字段（Field_1_60_1_69876_001）。实际 8 行、ID 1..15、两列 signed immediate；不得用参考 71542 只覆盖 1..4 的静态映射，不给未知字段赋予猜测含义。

## 实现方案与验收

- 先扩展已有有界 WDC5 reader，精确约束 table/layout、字段数、未缺失/未加密、行数；复用 validated RecordIds 和 ReadScalar32，signed immediate 做实际符号扩展。遍历全部已验证 ID，输出数字 ID/contentSet/未知字段作为只读诊断，未知不解释，保留负/零 sentinel，不创建虚构映射。synthetic fixture 验证外置 ID、字段顺序、signed 值及拒绝错误 layout；真实 CASC 8/8 实测为第二验收。不得把原始 DB2 资产入库。
- 后续 Cfg_Configs/Regions/Categories 按独立 71619 DBD 与实际 layout/字段顺序建读者，解析 copy 与压缩，区分账号授权 region 和 Realm packed region；不要把已验证的 FileDataID 或表头当作已解析字段。Cfg_Languages / Cfg_ContentSet 尚无明确独立 FileDataID 证据，不猜测不存在的表。
- 只有明确来自目标数据的 cfg id/content set/super district 映射才进入可配置只读 Realm catalog；数据不足时保留 empty/offline；授权数据库另采用 additive migration 或明确 read-only query，生产不自动迁移。真正 World online 状态要以合法认证、实际监听与健康状态为准。


## Cfg_SuperDistrict 实际解码（2026-12-24）

有界 WDC5 reader 对外置 ID、signed immediate 两列、正确 layout 和完整无加密行进行验证。合成 fixture 1/1（0.02 秒），实际 CASC 71619 8/8 解码退出 0：

| SuperDistrict ID | ContentSet ID | 未知整数（不解释） |
|---:|---:|---:|
| 1 | 136 | 102 |
| 2 | 137 | 7 |
| 3 | 138 | 7 |
| 4 | 140 | 144 |
| 5 | 13 | 0 |
| 7 | 156 | 15 |
| 14 | 136 | 15 |
| 15 | 139 | 102 |

**136 对应两个不同 district（1 与 14）**，不能从 ContentSet ID 单向推断唯一规则区，也不能照搬 71542 的 1～4 硬编码映射。未来显式 Realm catalog 必须携带并验证 (SuperDistrictID, ContentSetID) 对，不自动 fallback。仅数字元数据/读取结果，不上传原始 DB2。


## P2-D2b 显式 Realm 数据库目录实现方案

- 新增 additive migration `2026_12_24_01.sql` 的 `forever_bnet_realm` 表，**不插入默认行、不改 legacy realmlist、不含 online 字段**。realm_address 固定32位（region/site/id 分量非零）唯一；game_region 单独显式、按当前游戏账号授权过滤；client_build 精确 71619；name UTF-8 非空、有界，cfg_timezone/category/rules/language/content_set/super_district 均明确配置。八组 SuperDistrict/ContentSet 对已经目标客户端核实，SQL CHECK 和 C++ catalog 双重校验，不自动 fallback 或按 ContentSet 反推 district。
- Cfg_Configs 与 Cfg_Categories 继续读完实际目标 ID（包含 copy）；确认后校验 catalog 中 cfg_rules/category 数据；Cfg_Regions 数字字段独立诊断，不自动认为与账户 region 或 realm packed region 等价。尚无 Cfg_Languages/Timezone 的完整映射证据，因此只接受显式正整数，并保持 offline，不承诺其值为正式客户端已验证内容。
- `ModernAuthRepository::ValidateSchema` 必须 prepare-only 探测新表与必需字段，新增 prepared SELECT 按 address 排序 LIMIT 129（实际允许 ≤128 行），严格解码名称/数值，再构造 immutable ModernRealmCatalog。服务启动时加载一次，缺表/错字段/超量/错误 pair 失败且不监听；配置改变重启后生效。新增权限为该表 SELECT，既有 service 权限不扩大到 legacy 写入。
- 真实隔离 MySQL 迁移两次并验证 legacy 表结构未变、默认目录空；构造两个明确合成 offline realm（不同授权 game region），检查错 build/错 pair/重复地址/非法分量拒绝；真实 standalone TLS 动态 SRP2 后实际 MySQL 目录查询与选定游戏账号 region 筛选，解压确认仅该 region 的目标 Realm/离线状态、另一 region 不泄漏，Join 始终拒绝。先实际证据、后更新 README/commit/push；不能标记真实客户端可玩。


## Cfg_Configs / Cfg_Categories / Cfg_Regions 实际解码

按对应 71619 DBD 与实际 layout 验证完整可读行，copy 行按已验证源记录解析。合成 category copy ID 与不可读拒绝测试 1/1；实际三个 CASC probe 均退出 0：

- Cfg_Configs：4 physical + 10 copy，共 14 个 ID，连续 1–14。已读取 PlayerKillingAllowed / Roleplaying 数字字段，均为 0/1；如 1=(0,0)、2=(1,0)、7=(0,1)、9=(1,1)。只证实本地字段，不推断完整规则行为。
- Cfg_Categories：90 physical + 10 copy，共 100 个 ID，精确集合 1–52、55、56、58、159–175、179–199、201–207；其他 ID 不得作为 71619 默认 category。
- Cfg_Regions：249 physical，实际 Region_ID 数值集合包含 70，也包含大于 255 的值（最大 3435）；不能将它与 8 位 packed Realm region 或授权 game-region 混用，当前仅诊断。

以上最小数值元数据用于版本固定验证，不导出原始客户端表。后续 SQL/C++ catalog 对明确 config/category ID 与区/内容对做校验。


## P2-D2b 实际验收（2026-12-24）

增量 migration `2026_12_24_01.sql` 新建 `forever_bnet_realm`，默认没有任何记录、无 online 字段。SQL CHECK 校验地址三部分、game region、精确 71619、名称大小、真实 category/rules ID 和八组区/内容 pair；C++ catalog 对相同目标元数据再次校验（136 可对应 1 或 14，不自动推断）。MySQL repository prepare-only startup 新表检查、prepared read-only snapshot，LIMIT 129 拒绝超过128条；独立 bnetserver 启动时读并传递 immutable catalog，不改 legacy 表或自动迁移。

独立 MySQL 8.4.13 fixture：两次应用 migration、无 legacy 结构改变、默认空、错 build/pair/category/rules/address/重复主键拒绝。服务账户仅新增表 SELECT。真实两个 bnetserver 子进程，第一验证默认空，第二显式合成两个离线 Realm（不同 game region），TLS/HTTPS SRP2 后实际数据库读目录，只返回当前授权 region 的 71619 Realm、拒绝另一 region、拒绝未验证 Join；两次票据消费均恰好一次，优雅退出后端口释放，隔离数据库停止。专项 3/3（32.98秒），完整回归 17/17（43.92秒）。真实客户端进入 World 仍未验证。
