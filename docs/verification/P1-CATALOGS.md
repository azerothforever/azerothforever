# P1-C 验证：区域、种族、职业、液体目录

真实 71619 本地 CASC 探针输出与固定参考布局一致：

| 表 | layout hash | 记录 | 实际样本 |
|---|---|---|---|
| AreaTable | 0x9995B797 | 1375/1421 可读，46 加密 | ID 9 北郡山谷，continentId 0，parentAreaId 12 |
| ChrRaces | 0x4F44C796 | 58/58 | ID 1 clientFile=Human |
| ChrClasses | 0xAFC9B0C2 | 9/9，内联 ID | ID 1 clientFile=WARRIOR |
| LiquidType | 0xD1ECEEC9 | 57/57 | ID 1 Water，SoundBank 0，MaterialID 1 |
| LiquidMaterial | 0x98E5D7AA | 4 行 + 1 copy | IDs 1,2,13,146；130 为 ID 1 的 copy |

Map.db2 回归验证仍为 75/81，可读地图 ID 0/1 的 WDT 数据引用保持不变。加密记录不视为不存在。

## 测试

- `forever_casc_probe`、`forever_wdc5_test`、`forever_terrain_test` 编译成功。
- 两项 CTest 全部通过，包括已验证职业布局的 inline ID fixture 与未知 inline schema 负向测试。
- 真实六张表验证：种族、职业和液体两表退出码 0；区域和 Map 表因加密尾部退出码 3。

已证实坐标区名、种族职业 ID 及液体类型与材质引用。未完成种族职业组合、外观/角色创建规则、液体高度或实际游戏协议。
