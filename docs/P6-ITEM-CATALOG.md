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
