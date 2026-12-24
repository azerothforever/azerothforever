# P5-D1 真实 NPC 与游戏物体显示目录

## 目标
从本地 WoW Forever 1.60.1.71619 CASC 读取 CreatureDisplayInfo、CreatureModelData、GameObjectDisplayInfo，建立 NPC 显示 ID、模型 ID、模型 FileDataID 以及 GO 直连模型/替代显示字段的只读关系。复用 P1 WDC5 与 P4 ChrCustomizationModel 目录。目录存在不代表真实客户端更新包格式、对象生成/可见性、碰撞或创建权限；不新增 production handler、SQL 或客户端改动。

## 真实文件头与参考
参考 [固定版本 DB2Metadata](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h) 和 [DB2Structure](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Structure.h)，实际本地探针确认下表。只取必要字段，不复制参考实现。

| 文件 | FileDataID | table/layout hash | 记录/可读/加密尾部/copy | 字段 |
|---|---:|---|---|---|
| CreatureDisplayInfo | 1108759 | BFDAF9F1/7275F5F6 | 14239/14213/26/0（初步 header，原 reader 未验证 19bit inline ID） | 28 |
| CreatureModelData | 1365368 | 7F695FA5/0F5449F8 | 1175/1175/0/24 | 34 |
| GameObjectDisplayInfo | 1266277 | 6D100DCB/16D1DD61 | 3262/3251/11/20 | 9 |

## 实现
- CreatureDisplayInfo 精确 table/layout/fields/index=0 的 signed immediate 19bit ID 才新增支持；沿用原 reader 的 bit range、非负/唯一/ID min/max 与严格加密尾部检查。绝不对加密位置补零、猜 ID、提取解密材料。
- 复用 ReadScalar32、FindRecord。CreatureDisplayInfo column1 ModelID（uint16）；CreatureModelData 外置 ID，column2 FileDataID（uint32），GameObjectDisplayInfo 外置 ID，column1 FileDataID、column5 替代显示类型、column6 creature 显示链接、column7 item 引用（有符号）。记录和 copy 仅来自可读项；copy 返回验证原始 source ID 与继承值。严格 layout 与计数，输出本地临时 stdout 数字元数据，不写客户端资产。
- 独立 Python 检验 declared/readable/unavailable/sections/copies、ID 唯一及 copy 源值，关联 display->model->FileDataID、GO positive/nonpositive/alternate creature link、P4 127 个外观记录的 display link。完全可读模型缺失与部分加密显示未解析必须分开；不将替代类型、0 或负值推测为可用模型。不将 FileDataID 存在等同于模型文件已实际读取或可见性确认。
- 不生成新数据表，不上传原文件、游戏资产或大规模行明细。提交代码、文档及合成 fixtures。后续如实际模型 header/物体可见实体证据可获得，范围单独明确后再推进。

## 验收
WDC5 fixtures 覆盖新 inline ID、错误 hash/bit width/负值、encrypted prefix、copy 与 signed 读取、边界；Python 合成校验计数、重复、失配、未解析。CASC Release 编译、2/2 CTest、Python 回归、C++ 规范；真实只读执行聚合脚本并记录实测。未知客户端内容保留未核验，不宣称已支持真实 NPC 显示。

## 真实结果

2026-12-24，Win64 Release：14213 条可读 CreatureDisplayInfo 的 19-bit inline ID 全部验证；26 条位于 11 个加密尾部 section 未读。CreatureModelData 1175 原始记录 + 24 copy = 1199，完整可读；14213 条显示全部链接至该模型目录，14209 条模型 FileDataID 正值、4 条链接至 FileDataID=0（2 个模型记录为零）。P4 127 条 ChrCustomizationModel 全部可通过 display→model→positive FileDataID 关联。

GameObjectDisplayInfo 3251 原始记录+20 copy=3271；11 条（2 section）加密未读。3250 条直连 FileDataID 正值，21 条为零；65 条正值 creature display 引用全部可关联 positive model file，20 条 item 正引用仅统计未解释。替代显示字段计数 0:3187、1:64、2:20，不推断含义。模型目录 1071 个去重正值 FileDataID，GO 3224，交集 254，合计 4041 个可能模型文件引用。本阶段未打开这些模型文件，不宣称资源存在/可读或 NPC/GO 已可见。

CASC Release probe/WDC5 test 编译成功，CASC CTest 2/2，Python 78/78，C++ codestyle 通过。独立真实脚本 `python -B tools/forever-casc/verify_display_catalog.py` 输出聚合统计；文件/模型头的实际验证留 P5-D2。未修改客户端或导出资产。
