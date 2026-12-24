# P4-A3 角色模型和自定义目录（2026-12-24）

## 设计与当前阻塞

目标 71619 只读 CASC，无游戏资产上传。来源 [ForeverCore DB2Metadata 719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h) 与 [DB2Structure](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Structure.h)。

- 实际 ChrRaceXChrModel 3490304 已完整读出 116/116，table A7E150FE layout A203BC29，4 fields、recordSize3；读取 race/model/sex/allowed slots。
- 参考 ChrModel 3384313 layout 03FAB755 index field2；ChrCustomizationOption 3384247 layout DCC2A86E index1；ChrCustomizationChoice 3450554 layout 9559C358 index1。目标 CASC 文件存在，但通用 reader 拒绝未验证 ID layout，不能把参考布局当作已经验证。
- 先增强 ID 模式失败诊断，只输出已读内存中的 header/table hash/layout/record count/index field/column compression 及 width 元数据，限长检查，原失败 exit 保持，不导出字段值或资产。随后依据真实 header 对明确 table/layout/field/index 添加 inline 32-bit ID 白名单（旧 ChrClasses inline8 保留），校验 direct / bit packed、signed 非负、范围、唯一性和原有 section/copy/relationship 限制。未验证模式仍拒绝。
- 后续读取模型 ID/sex、option model ID/flags/requirement、choice option ID/requirement，独立关联检查，验证真实组合和允许缺失的条件引用；没有证据的 requirement 或模型不开放。目录关系不等于可选外观授权。未接入真实创建或角色数据库。

验收：错误 ID mode 仍失败但有诊断；真实表头核对，严格合成 inline32（direct/packed、错误宽度、重复/越界）和完整 native regression；之后真实目录解析和独立关系验证。

### A3a 实际 ID 失败诊断

三表完整 CASC 读取后原 parser 均 exit1，诊断显示：ChrModel table 49349C6E/layout 03FAB755/127 rows/index2/17 fields/recordSize36，signedImmediate 10-bit；ChrCustomizationOption table 2FB7905B/layout DCC2A86E/1173 rows/index1/13 fields/recordSize16，signedImmediate 15-bit；ChrCustomizationChoice table 681D0F3D/layout 9559C358/10449 rows/index1/11 fields/recordSize16，signedImmediate 18-bit。只新增上述三个 table+layout+fieldCount+index 的精确 signedImmediate 宽度；不支持未观察到的 direct32 变体（旧 direct8 已验证保留）。

### A3a 验收

新增严格目标内联 signedImmediate 10/15/18-bit ID；未知 layout/hash、错误宽度、负 ID、重复 ID 合成拒绝；CASC 2/2（0.04 秒）。实际三表完整解析：ChrModel 127/127（ID 1–278）、ChrCustomizationOption 1173/1173（1–9496）、ChrCustomizationChoice 10449/10449（1–79307），均无加密不可读、无 copy，exit0。只完成目录 ID 层，不代表关联已验证。

## A3b 关联验证实施前细化

严格复用完整 table/layout/field 检查：ChrRaceXChrModel (race0, model1, sex2, allowedSlots3)；ChrModel (sex3, display4, flags6)；ChrCustomizationOption (flags3, model4, requirement10)；ChrCustomizationChoice (option2, requirement3, visibilityRequirement4)。输出每条 numeric 行，signed byte/int 保留原值。choice 表独立上限 16384，仅扩展该已验证目录，其他表保留 2048。

独立 Python 读取同一 target 的 race、各外观表，验证精确数量、ID 唯一、race 与 model、option 与 model、choice 与 option 的引用。对 0/负值或不同 sex 等异常分开计数，不推断可用性；不能将不存在关系算成有效可选项。Requirement/visibility 只保留 ID 并统计，尚未读取实际条件表不做授权。输出仅统计，所有数值证据不写入数据库或角色。

### A3b 真实结果

Win64 CASC C++ 2/2（0.03 秒），Python 5/5；独立脚本真实读出完整目录且 exit0：
- 116/116 race-model 关系均有真实 race 和 model；26 个关系的 sex 值与 model sex 不同，因此保留差异，未推断 unisex 或可选规则；相同 sex 的去重 model 有 78 个。
- 1165/1173 option 指向已存在 model，另 8 个 model 非正值单独保留，未发现缺失的正数 model ID。
- 10449/10449 choice 指向存在的 option，未找到缺失引用。159 个 option requirement 为正；10449 个 choice requirement 全为正，且 29 个 choice visibility requirement 为正，无负 requirement/visibility。需进一步校验条件表，禁止把引用存在当作授权。
- 下一阶段真实额外目录头：ChrCustomizationReq 3450453，61431A65/CA154412，49 物理记录+447 copy、全部可读、9 fields；CharacterLoadout 1344281，E00A47FB/713CE8BB，123 declared/114 可读/9 加密不可读（exit3）、5 fields；CharacterLoadoutItem 1302846，65C39BA7/0C7A1862，846/846、2 fields。后续需保守解析 2 元素 race mask，尊重加密缺失和 copy，不凭空填补。

## A3c / P4-A4 条件和开局装备依赖（实施前）

根据上面三表真实头部及参考 DB2Structure：
- ChrCustomizationReq 完整 49+447 copy，字段 1 Flags、2 ClassMask、3 RegionGroupMask、4 AchievementID、5 QuestID、6 OverrideArchive、7 ItemModifiedAppearanceID、8 双元素 RaceMask。读取全部 ID 含已验证 copy，条件只保留原始值与引用，不解释解锁。
- CharacterLoadout 部分可读（114/123），字段 0 class signed byte、1 purpose signed int、2 context byte、3 未知 signed int、4 双元素 RaceMask。参考将 purpose 9 用于创建角色；该字段只生成候选数据。对 9 不可读行保持明确未知，绝不推断缺失行。
- CharacterLoadoutItem 完整 846，字段 0 loadout unsigned16、1 item unsigned32。独立验证所有 item→loadout 关联，未可读引用按未知记录单列，不能归入已验证创建清单；不自动创建物品、写 DB 或复制游戏资产。
- 只支持已观察到的 WDC5 palletArray 两槽（compression4，array size2，index width 1..32，严格区间），保留两组 uint32 原值，不凭空组合 race bit。测试合成 palette index、错误 array size、越界、复制 ID、部分加密记录；真实独立脚本校验 Option/Choice 正数 requirement references、loadout item references 与目录实际一致。明确不授权任何创建/外观。

### A3c 可见性引用进一步核实

初步交叉校验发现可见性 ID 1/3/5/6 不属于 ChrCustomizationReq，核对上游 metadata 后明确另有独立 ChrCustomizationVisReq (4724136)。真实目标 table 792F71F4/layout 52C27B83，3 物理记录 + 1 copy、2 fields，完整读取。独立记录该表 ID、两个未知数值不解释；可见性引用只与该表核对，不与普通 requirement 混淆。

### A3c / P4-A4 最终实测

CASC C++ 2/2（0.04 秒）、Python 7/7，真实七表综合独立校验 exit0。ChrCustomizationReq 49 物理记录 + 447 copy = 496 个有效 ID，所有 159 个正数 option condition 和 10449 个 choice condition 均找到引用；可见性另表 3+1=4 ID（1/3/5/6），全部正数 visibility 引用存在。未解释条件或开启外观。
CharacterLoadout 114/123 可读，9 encrypted unavailable 保留；52 个 purpose9 且 class 在目录的候选 loadout，846/846 个完整 loadout item 都指向可读 loadout，其中 385 指向该候选集合。未推断加密行、未验证具体 item 数据/条件或写入角色。双槽 palletArray 严格 index/width/array size/copy 验证通过。不等于完整创建、备装或正式客户端登录。
