# P6-A：技能与法术数据适配

## 范围与依赖

目标本地 wowf/CN 1.60.1.71619，复用现有只读 CASC/WDC5。
P5 的有限候选移动不等于正式客户端可玩。P6 不修改生产 SpellMgr、施法 handler、数据库或玩家技能授权，先验证实际数据关系。
参考 [ForeverCore 固定版本 DB2Metadata](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h)
及同提交 DB2Structure，仅用于 FileDataID、列含义和布局假设，以实际客户端文件验证，不复制参考实现。

## P6-A1 实际源目录与关系

| 表 | FileDataID | 实测 table/layout | 实测可读覆盖 |
| --- | ---: | --- | --- |
| SpellName | 1990283 | 46C66698/782EE721 | 17218/17845 原始记录，14993 可读 copy，15 加密尾部 |
| SpellEffect | 1140088 | F04238A5/5362E3D4 | 43186/44539 原始记录，0 可读 copy，15 加密尾部 |
| SkillLine | 1240935 | B53DC9D6/6763217C | 154 声明记录，inline field5/compression5/13-bit 待验证 |
| SkillLineAbility | 1266278 | FF4446F6/224F7EA0 | 7846/7855 声明首段，inline field2/compression5/17-bit 待验证 |

SpellName 只读取 ID、copy 来源和字符串存在性/字节长度，不导出实际名称字符串。
SpellEffect 读取 ID、关系块 SpellID、EffectIndex、DifficultyID、Effect、EffectAura 和 TriggerSpell 原值。
严格已测 WDC5 固定布局，校验关系 12 字节头、完整行数/唯一行索引/min/max、可读区及 copy 绑定；
使用顺序遍历避免大型目录 O(n²) 扫描。原始有符号字段保留其值，不等同于老核心 ID。
Python 独立校验输出布局、覆盖、ID 唯一、copy 来源、范围和 SpellID/TriggerSpell 对可读 SpellName 的交集；
缺失或加密记录明确未知，不以未命中判定不存在，不生成映射或补齐伪记录。

## 后续阶段

- P6-A2：验证 SkillLine/SkillLineAbility 的 inline ID、关系与职业/种族 mask 原值，连接可读目录。
- P6-A3：基于可验证出生职业、旧核心只读数据和现代目录证据筛选技能候选，缺乏确认的技能保持未知。
- P6-B：物品基础及相关效果、职业装备证据；P6-C：任务关系、条件和本地候选。
- P6-D：最小离线技能状态、错误数据拒绝和受控实验，只有明确协议、运行时和数据证据才研究实际施法。

## 验收

使用本地客户端只读验证，独立报告计数、引用交集、未知，C++ 普通/native Release、CASC CTest 和 Python。
新增错误布局、关系重复/截断、copy 无源、超界值和缺少证据回归。不写生产状态、不导出 DB2 或字符串、
不上传客户端数据、不声称支持正式登录或施法。

## P6-A1 实测结果（2026-12-25）

SpellName 610419 bytes，首段 17218 原始记录及 14993 copy 共 32211 可读 ID，
其中 32197 名称非空、14 空名称；627 原始及元数据声明的 362 copy 位于 15 个未读加密尾部。
SpellEffect 1784884 bytes，43186 可读原始记录，1353 加密未读，读到完整 345500 bytes 父关系块。
43186 条 (SpellID,DifficultyID,EffectIndex) 唯一，无组合重复，EffectIndex 范围 0..29，178 种原始 Effect。
32205 个不同 SpellID 中 32193 个非空名称、1 个空名称、11 个未命中可读名称；
对应效果记录 43172/1/13。正数 TriggerSpell 引用中 4099 条命中非空名称、378 条未命中，
38709 条为零；未命中均不推断为无效或不存在。DifficultyID 原值为 0,9,184,186,197,198,215,226。
实际名称仅检查长度，未导出客户端字符串；忽略目录的聚合报告 spell-catalog-71619.json 不含名称。
Win64 普通 Release/CASC CTest 2/2、Python108/108 通过；后续 A2 核对 SkillLine 和 SkillLineAbility，
不直接重用 3.3.5a 法术定义。
native Release/WDC5/terrain CTest 2/2、C++ style/Git diff 通过。

## P6-A2 技能线关系设计

实际 71619 的 SkillLine inline ID 位宽 13，SkillLineAbility inline ID 位宽 17；均为 signed immediate。
只添加这两个 table/layout/field/index/width 的严格白名单，拒绝任意其它 inline 布局。
SkillLine 输出 ID、父技能线和 SpellBookSpellID 原值；验证可读父引用。
SkillLineAbility 的关系记录必须覆盖每个可读行，独立与 inline SkillLine 字段一致；保留 Spell、ClassMask、
AcquireMethod、MinSkillLineRank 及两个 RaceMask 原值（仅实际验证的列压缩方式，未证实不靠猜测补齐）。
用 Python 独立核对 ID/关系/范围/重复和 SpellName、SpellEffect、SkillLine 目录交集。
正数引用未命中可读目录保持未解析，掩码不解释为角色权限、不推断训练获得或初始职业技能。
不导出本地字符串、生成技能 SQL 或修改游戏状态。

## P6-A2 实测结果（2026-12-25）

SkillLine 12508 bytes，154/154 完整可读，inline ID 6..3016。140 父 ID 为零、14 可读父引用，
154 个 SpellBookSpellID 原值均为零。SkillLineAbility 348022 bytes，7846/7855 可读，
9 加密尾部（每段 1 行），inline ID 69..60362，7846 个关系索引完整且与 inline SkillLine 一致。
7846/7846 引用可读 SkillLine；6719 引用同时有可读非空名称和效果父记录，1127 未命中可读法术目录。
技能线/法术组合 7820 组、26 重复行（保留，不合并）；AcquireMethod 原始 0/1/2/3 各 6985/63/403/395，
MinSkillLineRank 1..150。ClassMask 原值 42 种，5043 为零；RaceMask 双槽 WDC5 compression4
offset132/size5/packed offset68/width5/array2，27 种原值组合，7652 双零、29 双全1。
不解释零或全1为权限、不猜 1127 缺失引用。实际聚合 skill-catalog-71619.json 位于 ignored verification。
普通/native Release 与 WDC5/terrain CTest 各 2/2、Python110/110、C++ style/diff 通过。
下一步 P6-A3 对照不可变旧启动技能和法术快照，寻找有正面证据的现代候选。

## P6-A3 出生技能与动作栏证据设计

读取不可变 base 快照 playercreateinfo、playercreateinfo_skills、playercreateinfo_action、
playercreateinfo_cast_spell、playercreateinfo_spell_custom（允许明确空表）。
固定 schema 与唯一完整 INSERT，校验行字段数、范围、主键重复、注释边界及空表；
不运行 SQL、不连接生产数据库。按旧 ObjectMgr::ForEachRaceClass 的 1-based mask 口径扩展旧行，
仅限已实测现代 CharBaseInfo 与旧 playercreateinfo 的交集，保留不匹配组合。
旧动作栏类型 0x00 为 spell（Player.h ACTION_BUTTON_SPELL），非 spell 单独计数。
按组合对比 SkillLine、SpellName/SpellEffect 与 SkillLineAbility；区分 ID 未命中、空名称、缺失效果、
有/无可读能力关系及其技能线是否在旧启动候选中。对能力 ClassMask 与现代 ChrRaces raceBit
只报告原始 bit 交集，零、全1、无位及未知位各自分类，绝非授予条件。
旧 GetSkillRaceClassInfo、现代训练/技能获得、热修订及任务前置未证实，不能从同 ID 推断可学习或施法。
输出有界聚合（不导出客户端名称），以现代 56 组合/旧实际交集复核、所有输入行覆盖及拒绝测试验收。

## P6-A3 实测结果（2026-12-25）

实际 56 个现代种族/职业候选与旧 62 个组合：交集 40、现代独有 16、旧独有 22。
77 条旧启动技能、283 条动作栏、2 条自动施法、0 条自定义法术快照。
65 条技能规则覆盖交集，12 条不适用；676 个唯一组合/技能全部命中可读 SkillLine。
283 动作栏中 115 条不在交集，168 条属于 40 个交集组合且均为法术（type0）。
148 条有非空可读名称和至少一条效果，20 条两者均未命中，不推断不存在。
旧启动施法 1 条规则覆盖 8 个交集组合（另 1 条无交集），8/8 有非空名称及效果。
168+8 法术行共 156 个唯一组合/法术，156 行有可读能力且关联同组合的可读旧技能线，
20 行无可读能力；能力引用共 158 条（多个能力行保留）。
ClassMask 原始位 90 命中、68 为零；RaceMask 25 命中、131 为零、2 原始位未命中。
即使名称/效果/技能关系命中，2 个种族位未命中仍必须保留不匹配证据，零也不解释为权限。
旧快照只读，未执行 SQL；实际聚合 start-skill-candidates-71619.json（ignored）不含游戏名称。
Python113/113 和 Git diff 通过，本阶段未改 C++。后续 P6-B 物品目录及启动装备关系。
