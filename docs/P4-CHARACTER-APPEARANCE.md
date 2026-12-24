# P4-A3 角色模型和自定义目录（2026-12-24）

## 设计与当前阻塞

目标 71619 只读 CASC，无游戏资产上传。来源 [ForeverCore DB2Metadata 719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h) 与 [DB2Structure](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Structure.h)。

- 实际 ChrRaceXChrModel 3490304 已完整读出 116/116，table A7E150FE layout A203BC29，4 fields、recordSize3；读取 race/model/sex/allowed slots。
- 参考 ChrModel 3384313 layout 03FAB755 index field2；ChrCustomizationOption 3384247 layout DCC2A86E index1；ChrCustomizationChoice 3450554 layout 9559C358 index1。目标 CASC 文件存在，但通用 reader 拒绝未验证 ID layout，不能把参考布局当作已经验证。
- 先增强 ID 模式失败诊断，只输出已读内存中的 header/table hash/layout/record count/index field/column compression 及 width 元数据，限长检查，原失败 exit 保持，不导出字段值或资产。随后依据真实 header 对明确 table/layout/field/index 添加 inline 32-bit ID 白名单（旧 ChrClasses inline8 保留），校验 direct / bit packed、signed 非负、范围、唯一性和原有 section/copy/relationship 限制。未验证模式仍拒绝。
- 后续读取模型 ID/sex、option model ID/flags/requirement、choice option ID/requirement，独立关联检查，验证真实组合和允许缺失的条件引用；没有证据的 requirement 或模型不开放。目录关系不等于可选外观授权。未接入真实创建或角色数据库。

验收：错误 ID mode 仍失败但有诊断；真实表头核对，严格合成 inline32（direct/packed、错误宽度、重复/越界）和完整 native regression；之后真实目录解析和独立关系验证。
