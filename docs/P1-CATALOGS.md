# P1-C：区域、种族、职业与液体表

## 真实 71619 调查结果

| 表 | FileDataID | 参考 layout hash | 实测记录与状态 |
|---|---:|---|---|
| AreaTable | 1353545 | 0x9995B797 | 1375/1421 可读，46 条加密尾部，layout 匹配 |
| ChrRaces | 1305311 | 0x4F44C796 | 58/58，layout 匹配 |
| ChrClasses | 1361031 | 0xAFC9B0C2 | 现有外置 ID parser 拒绝，需验证 inline ID |
| LiquidType | 1371380 | 0xD1ECEEC9 | 57/57，layout 匹配 |
| LiquidMaterial | 1132538 | 0x98E5D7AA | 4 实体记录 + 1 copy，layout 匹配 |

参考 [DB2Metadata](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h) 和 [DB2Structure](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Structure.h)。

## 实现范围

- 仅当真实 header layout hash、列数和 index field 与参考 ChrClassesMeta 一致时接受该已验证的 inline ID 模式（43 字段，index field 29，uint8）。复用有界 scalar decoder。其他未经验证 inline/sparse 表保持显式拒绝。
- 将已验证布局的普通标量和字符串逻辑统一用于 ID→record 查询。不要用相同字段索引猜测不同表；string 通过 section 的逻辑地址转换，且必须在可读表和字符串范围内。
- 真实 AreaTable ID 9，检查父区 ID、continent、名称/zone token；用于核验已读 ADT 的 AreaId。
- 真实 ChrRaces ID 1 和 ChrClasses ID 1，读取客户端文件标识，证明角色创建数据基础；不因这些行存在就假定种族职业组合可用。
- 读取 LiquidType 的类型名称、SoundBank 和 MaterialID，确认引用可在 LiquidMaterial 中按真实 ID（含 copy table）解析。第一期只核验 lookup，不转换液体高度、碰撞或水域行为。
- 拒绝未匹配 layout、非法内联 ID、缺失或加密记录。不得输出完整客户端表。

## 验收

构建、运行现有 WDC5/terrain 单元测试。添加已验证 inline ID 正负 fixture，验证实际 ChrClasses 表能够解析 ID、记录数和 class token；AreaTable/ChrRaces/LiquidType 的指定记录真实可读。保留加密记录部分状态，未读取的记录不视为无效或不存在。

验收结果：[P1-C 真实目录表验证](verification/P1-CATALOGS.md)。ChrClasses 9 条真实内联 ID 已通过，其余表与地图回归结果记录在验证文档。
