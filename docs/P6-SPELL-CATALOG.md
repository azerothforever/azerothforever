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
