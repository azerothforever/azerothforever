# P1-C2 / P4-A：角色种族职业基础数据

## 预先设计（2026-12-24）

目标客户端仍为 wowf cn 1.60.1.71619。使用目标本地 CASC 只读实测，参考 GPL-2.0 [ForeverCore 719197e DB2Metadata](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h) 与 [DB2Structure](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Structure.h)，不可直接假定参考 build 的游戏规则。

实际头部读取成功：
- ChrRaces 1305311，table 53F1783C / layout 4F44C796 / 51 fields，58/58。
- ChrClasses 1361031，table F5889D8C / layout AFC9B0C2 / 43 fields，9/9。
- CharBaseInfo 1343386，table 3067A8F8 / layout FEC46FB7 / 3 fields，56/56，recordSize 2（需按列压缩逐字段读）。
 
先扩展 strict WDC5 读取输出所有 race/class record ID（仅目录存在性，不等于可创建），以及 CharBaseInfo 的三个 signed byte 字段 race、class、otherFactionRace。限制正 race/class 与有界 signed other，未知布局/缺失加密记录/重复组合拒绝。独立校验 CharBaseInfo 每个非零 race/class 都存在于实际同版目录；otherFactionRace 仅保留原值，不能擅自映射可玩阵营。测试合成 direct/common/重复/压缩值越界和错误 layout，真实数据仅输出数值元数据，不提交原始文件。

此阶段仅为 P4-A 数据基础。角色可创建还需要明确 playable flag/variant/Realm 规则、服务端 playercreateinfo、授权账号、外观和命名验证。未验证的组合不开放角色创建，也不更改现有角色库。

## P1-C2 实测

CASC native CTest 2/2（0.15 秒）；独立 Python 2/2，错误 ID、重复组合、遗漏记录、错误 layout、signed byte 越界拒绝。真实目标本地 CASC 三表完整读取成功：58 race、9 class、56 个唯一 CharBaseInfo 组合，所引用 race/class 全部存在于对应目录。class ID = 1,2,3,4,5,7,8,9,11；组合 race ID = 1,2,3,4,5,6,7,8,95,96；otherFactionRace 56 行实际值均为 0，不推断其含义。保留其他 race 目录仅用于存在性验证，未批准创建。无游戏资产导出，仅源代码及数字统计。

## P4-A2 预先设计：创建资格的目录证据

- 复用完整验证的 71619 ChrRaces / ChrClasses layout 和 strict column decoder。参考 [ForeverCore DB2Structure](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Structure.h)、[DBCEnums](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DBCEnums.h)；race 的外部 ID 对应 file fields 15 Flags、16 FactionID、26 StartingLevel、28 PlayableRaceBit，class 使用 file fields 14 Flags、15 StartingLevel。读取原值（signed 32-bit 维持符号）并按 ID 输出，严格匹配 table/layout/count，不缺失、不补值。
- 独立校验覆盖全部 race/class ID，输出实际存在组合且按参考 flag 排除 NPCOnly (0x1)、NotSelectable (0x200)、InternalOnly (0x1000000) 的候选，PlayableRaceBit 非负且小于 64。候选只是目录证据，不能作为服务端创建许可。若实际 flag/bit 值与公开参考不一致，以原值证据为准，不将异常补成有效。
- 合成 direct / signed common field、错误 layout 和缺失/重复行验证；实际输出数值统计，保留 71619 数据读取证据、不发布原始游戏资产。此步不修改角色数据库、Realm 玩法/账户授权，也不将 race/class start level 作为唯一开局规则。

### P4-A2 实测

实际 ChrRaces 有 15 个前置字符串字段（修正最初字段计数），Flags/FactionID/StartingLevel/PlayableRaceBit 编号为 15/16/26/28；ChrClasses 14/15。完整 58/9 行覆盖经独立 Python 验证，真实 56 个组合通过参考目录筛选。候选种族 ID 1–8 的 FactionID 分别 1、2、3、4、5、6、115、116，PlayableRaceBit 0–7；95/96 faction 3629/3628，bit 32/33。全部候选 race 起始级别 1、9 个 class 起始级别 1。此为客户端原值与参考字段对应证据，并非服务端许可、阵营规则或创建成功。C++ CASC 2/2（0.04 秒）、Python 3/3，真实独立验证 exit 0，未导出任何游戏资产。
