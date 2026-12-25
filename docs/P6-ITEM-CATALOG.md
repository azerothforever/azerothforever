# P6-B：现代物品目录与出生装备

## 范围与依赖

使用 71619 本地 wowf/CN 只读 CASC/WDC5，沿用 P6-A 法术目录和 P4 实际创建装备组验证。
参考 [ForeverCore 固定版本 DB2Metadata](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h)
与同提交 DB2Structure，仅用字段定义及布局假设，经本地实际证据验证。
不改生产 ItemTemplate/装备、掉落、经济逻辑，不创建物品、不补齐不可读记录。

## P6-B1 实测文件头与固定布局

| 表 | FileDataID | table/layout | 可读原始/声明、copy |
| --- | ---: | --- | --- |
| Item | 841626 | 50238EC2/9A2A4834 | 9070/9150, 22916 copy |
| ItemClass | 1140189 | B977271E/35680EB8 | 17/17, 0 copy |
| ItemEffect | 969941 | 4002A5B1/4CA77678 | 7608/7659, 5064 copy |
| ItemXItemEffect | 3177687 | 00CB674F/96F083AD | 12664/12716, 0 copy |
| ItemSparse | 1572924 | 参考 6FCC3191 | 实际 WDC5 sparse，当前严格读取器明确拒绝 |

Item、ItemEffect：单一可读前段，严格 external ID/copy 源；只取已知类型原值，
顺序遍历且复用已验证 copy 源数据。Item 输出 ClassID、SubclassID、InventoryType、IconFileDataID；
ItemClass 输出表内 ID 和 ClassID 原值，不关联表 ID 与 ClassID。ItemEffect 输出触发类型、槽位、次数、
SpellID、冷却、类别和专精/条件原值；不模拟效果。ItemXItemEffect 完整关系块绑定 ItemID 与 ItemEffectID，
验证行索引唯一、范围及 min/max。独立 Python 检查全可读覆盖及物品类别、物品、效果、法术引用交集，
未知与加密记录始终保留，copy 不推断缺失。P4 创建装备组将在 B3 连接，不以物品存在决定装备权限。

## 后续阶段

- B1 验收：实际四张非 sparse 表标识、覆盖、copy、父关系与独立关联计数；错误布局/关系/范围回归，
  普通/native CTest、Python 及 style/diff。
- B2：单独设计 ItemSparse 变长记录/offset map 严格解析；先检查实际格式与内容大小，不填充缺失。
- B3：连接已验证出生装备组与物品/效果/可读 ItemSparse；旧 item_template 只做候选比较，
  不将旧 ID、属性、职业/种族掩码直接套用。
- B4：只在真实格式与数据语义证据足够时构建离线物品状态，不授权装备/交易。

### ItemEffect 压缩原值差异

实际首行（ID10621）参考的 uint16 SpellCategoryID 列读到 pallet 原值 65536，超出参考类型。
不截断、不猜测有效类别。窄字段保留 WDC5 解码的完整 uint32 原值，独立统计超出参考宽度的记录，
有符号 Charges 仅报告可能的 16-bit/符号扩展范围；本阶段不解释为最终类型或游戏规则。

## P6-B1 实际验证（2026-12-25）

Item 31986 可读 ID（9070 实体+22916 copy），全部对应 17 个可读 ClassID；
85 个 class/subclass 组合，30376 行正 IconFileDataID，80 原始记录加密未知。
ItemEffect 12672 可读（7608 实体+5064 copy），12445 条同时命中可读非空 SpellName 与效果，
1 条仅有可读效果、205 条两者未命中、21 条零 SpellID；7244 个不同正 SpellID。
全部 12672 条 CategoryRaw 超出参考 uint16，完整原值保留且类别语义未验证。
Slot/Trigger/Spec 及 Charges 的参考宽度或有符号扩展范围未见其它越界；51 原始记录加密未知。
ItemXItemEffect 12664 可读完整关系，其 item/effect 组合全部唯一，12633 两侧可读，
7 仅物品可读、23 仅效果可读、1 两侧均未知；共 9016 ItemID（8993 可读）、12664 EffectID（12656 可读）。
52 原始链接加密未知，不以未命中判定不存在。所有计数和聚合 item-catalog-71619.json 均在 ignored 本地验证目录。
普通/native Release 及 WDC5/terrain CTest 各 2/2、Python115/115、C++ style/diff 通过。

ItemSparse 实际 WDC5 layout 6FCC3191，19417 声明、首段19327/54 copy，17 sections，
recordSize308、fields68、flags5、packedOffset307、pallet/common0，首段 offset3212，下段 offset6840198。
现有非 sparse 读取器拒绝；下一 B2 验证变长 offset map 与 ID/copy 边界，不能按 308 固定字节或猜测字符串位置。

## P6-B2a 变长 ItemSparse 目录设计

参考同一固定版本 DB2FileLoader.h/.cpp 的 sparse catalog 格式（只参考事实，不复制实现）：
40-byte section header 中 CatalogDataOffset/CatalogDataCount，目录依次为 uint32 ID 列、
8-byte copy 对、6-byte (uint32 absolute offset,uint16 record length)、独立外部 ID 表。
不改变非 sparse ReadWdc5 的拒绝策略；仅 FDID1572924 走专用只读 ItemSparse 目录读取器。
严格校验 WDC5 v5、实际 layout、字段/flags/recordSize、零 string/pallet/common/parent、
单可读首段及加密尾部的声明范围，绝不读取加密内容；检查首段目录及每条变长记录的完整边界、
唯一非零 ID、copy 真实源、无记录重叠/越界。独立 ID 列与 catalog ID 逐项对照，异常不修补、不推断。
输出 ID/source/offset/length 而非游戏字符串或实际字段值；Python 独立核对范围、记录覆盖、copy 绑定及
非 sparse Item ID 交集，标记仅一侧可读的 ID。测试截断、错误布局、重复 ID、copy 无源、重叠和加密边界。
完成后再独立验证变长字符串及物品数值字段，不以 header recordSize 作为每条长度。

## P6-B2a 实测结果（2026-12-25）

ItemSparse tableHash 919BE54E/layout6FCC3191，首段数据起点 3212，目录起点 6569188，
可读 prefix 6840198 bytes，独立外部 ID 与 catalog 逐行完全一致（0 差异）。
19327 个物理记录覆盖 6565976 bytes，长度 312..544 bytes（56 种），无重叠/间隙。
54 copy 全部来自可读物理行；19381 个可读 ID 全部命中非 sparse Item 目录，12605 Item ID 未命中可读
ItemSparse（不推断缺失或不存在），16 加密段 90 原始记录未知，无声明未读 copy。
严格拒绝错误布局、外部 ID 差异、重复 ID、copy 无源、截断、记录重叠和加密边界。
普通/native Release、WDC5/terrain CTest 各 2/2、Python116/116、C++ style/diff 通过。
聚合 item-sparse-catalog-71619.json 位于 ignored verification。未解释变长字段，不授权物品。
B2b 下一步核验真实变长字符串终止、字段宽度和必要的物品等级/质量/掩码/背包用途原值。

## P6-B2b 变长物品必要字段设计

基于 B2a 已核验目录与参考 719197e 的 ItemSparseMeta/Entry 事实，实际验证 68 个 sparse field metadata。
每个记录按五个 NUL 终止的变长字符串、后续已确认宽度及固定数组元素排列推进。
参考 5 个字符串之后的数值字段 5..34 为 32-bit、35..51 为 16-bit、52..67 为 8-bit；
数组 14/15/16 各10、21为2、27为5、42为2、55为3。只在实际 metadata 与 record 边界匹配才解释。
按实际记录大小校验 NUL、数值范围及尾部 pad（如实测存在）；不把 header 308 当行长度，
不越过记录、不输出名称或字符串正文。输出五个字符串的长度及必要数值：
Stackable/MaxCount、StartQuestID、RequiredAbility、AllowableRace 两槽原值、RequiredSkillRank/Skill、
ItemLevel、AllowableClass 原值、Bonding/ContainerSlots、RequiredLevel/InventoryType/OverallQualityID。
copy 必须复用已验证 source 字段，独立 Python 核对区间、逐行长度和 copy 原值，及 Item 的 InventoryType 一致性。
字段宽度/ID 引用若不一致，保留未知与差异，绝不截断、不直接授权装备、任务、物品或购买。
后续 B3 使用实际 P4 起始装备关系核验目录交集，不导出游戏资源。

## P6-B2b 实测结果（2026-12-25）

实际 68 字段 metadata 与参考数值宽度一致，五个 NUL 字符串后固定 302 bytes 数值区。
19327 原始行尾部零填充 0/1/2/3 bytes，各 3869/6342/4077/5039 行；
54 copy 复用已验证源，19381 条可读 ID 的 Display 字符串均非空（仅长度检查，不输出文本）。
19381/19381 与 Item 的 InventoryType 原值完全一致，物品等级 1..100、要求等级 0..100、Stackable 1..2500。
质量原值 0..7 分别 1564/9181/4008/2892/1680/38/14/4；Bonding0..5 分别 7030/8095/1295/47/2906/8。
156 行正 ContainerSlots、554 正 StartQuestID、2107 正 RequiredSkill、241 正 RequiredAbility，均未推断为授权。
83 种 ClassMask 原值（32767 为768、65535 为15810），8 种 RaceMask 原值（双全1 为19274）。
严格验证全行边界、copy、类型及库存类型关系；实际 ignored aggregate item-sparse-fields-71619.json。
每个数值仍为已验证原值，不是最终物品模板，未验证热修订、职业/种族规则及技能要求。
普通 Release CTest 2/2、Python117/117；下一步 B3 连接实际起始装备关系及技能前提。
native Release/WDC5/terrain CTest 2/2、C++ style/Git diff 通过。

## P6-B3 起始装备关系设计

只读 P4 已实测 CharacterLoadout 114/123（9 加密未知）、CharacterLoadoutItem 846/846。
参考 purpose9 且职业属于现代 CharBaseInfo 候选的 52 组为起始装备候选，不推断实际选择，
对应 385 条物品关系。按实际 FileDataID/build/table/layout/覆盖严格复验，分组报告全部和候选关系。
对每个 item 绑定可读 Item、ItemSparse、原始 InventoryType 一致性、可读 ItemXItemEffect 与 ItemEffect，
前置 RequiredSkill/RequiredAbility 对 SkillLine/SpellName/SpellEffect 做只读引用交集，
StartQuest 保留下一阶段任务引用。统计唯一 item、重复 loadout/item 关系；缺失不可读状态绝不补齐。
对 56 个现代角色组合只按 class ID 候选关联记录 raw RaceMask bit，分别报告零、全1、位命中/未命中，
ItemSparse classMask/raceMask 同样只报告原始位，不能从候选关系推出装备许可或默认发放。
旧 playercreateinfo_item 快照仅一个显式负数修正规则（职业6、item40582），按旧 race/class 选择口径
单独统计与现代候选交集，不执行 SQL、不将负数当作发放，也不冒充旧客户端 CharStartOutfit 数据。
验证真实聚合、Python 回归及 diff；不改生产代码或角色数据。

旧快照 schema 的 race/class 是 ID；只读迁移 2026_12_08_04.sql 将零保留、非零 ID 转为 1<<(ID-1)，与当前 ObjectMgr mask 遍历一致。

## P6-B3 实测结果（2026-12-25）

114/123 可读 loadout，9 加密未知；846/846 item 关系全部指向可读 loadout，
95 个唯一物品，846/846 同时命中 Item/ItemSparse，InventoryType 一致；无重复 loadout/item 对。
52 组参考 purpose9 候选覆盖 9 个现代职业，385 关系、94 个唯一 item，全部 Item 和 ItemSparse 可读。
全部 846、候选 385 行 RequiredSkill、RequiredAbility、StartQuestID 均为零；不由此推断没有其它条件。
全部 320 行有可读物品效果关系（320 effect 行）、526 无可读关系；
候选 146 行有可读物品效果关系（146 effect 行）、239 无可读关系。未验证效果实际施法。
56 现代组合均有同职业候选组：361 组合/组和2681 组合/物品行；组 RaceMask 原始位命中56、未命中305，
物品 classMask/raceMask 2681 行均为全1（不解释为许可）。
旧 base 快照唯一负数修正规则 0/6/40582/-1，与现代 56 组合无交集。
旧 schema 的 ID→mask 迁移及负数移除行为已核对，未运行 SQL，也未使用或伪造旧 CharStartOutfit。
聚合 start-item-candidates-71619.json 位于 ignored verification，Python120/120、Git diff 通过；未修改 C++。
下一阶段 P6-C 任务数据与原始条件证据。
