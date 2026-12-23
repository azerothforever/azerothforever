# P1-A：WDC5 DB2 读取与结构验证

> 目标：在 P0 已通过的本地 CASC 存储读取基础上，逐步引入真实 71619 WDC5 DB2 数据解析。
> 构建号 1.60.1.71619；产品 wowf；源数据保持在本机客户端，不提交到 Git。

## 1. 范围与可验证交付

先使用 Map.db2（FileDataID 1349477，实测 9,925 字节/WDC5）验证 WDC5 的固定宽记录格式。完整读取 CASC 文件，在内存中校验并解析 WDC5 元数据、列描述、section、记录范围、外置记录 ID、copy table 和基本关联数据；明确记录 layout hash 与实际记录数。仅在实际布局与参考 schema 匹配时才进入字段语义解码。

不声称支持尚未验证的加密 section、稀疏变长记录、hotfix 合并或整个 DB2 表集合。若目标表采用这些能力，先记录实际证据、完善本规格，再有界实现。当前阶段不修改旧核心 DBC 读取代码或协议，不导出客户端资产。

## 2. 已定位格式参考

[ForeverCore DB2FileLoader.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/common/DataStores/DB2FileLoader.h) 与 [DB2FileLoader.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/common/DataStores/DB2FileLoader.cpp) 作为公开格式参考。数据解析使用独立实现、逐字段边界检查。参考 [MapMeta](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h) 记录 26 字段及布局签名 0xD43AFAC3，尚未证明目标 71619 与之相同。

| 区域 | 固定宽 WDC5 格式 |
|---|---|
| 主表头 | 204 字节：magic、版本、128 字节 schema、记录数/字段数/大小、table/layout hash、ID 范围、locale、flags/index、总字段数，metadata/额外数据大小与 section 数 |
| Section 表头 | 每项 40 字节：TACT ID、文件偏移、记录数、字符串区大小、catalog 偏移、ID table 大小、关联数据大小、catalog 数和 copy 数 |
| Field entry | 每项 4 字节，逻辑字段位宽/位置提示 |
| Column metadata | 每项 24 字节：bit offset、bit size、附加数据字节数、压缩类型及三个类型相关参数 |
| 附加数据 | 按列先 pallet 值、pallet array 值，再 common 值，验证总长度 |
| 固定 section | 记录区 + 字符串区 + 外置 ID 区 + copy table + relationship 区，依实际 section 偏移读取 |

数值为 little-endian，禁止直接把未对齐的外部字节转为本机指针或用未校验长度分配任意大小缓冲区。

## 3. 设计

- 继续在 `tools/forever-casc/` 中发展现有独立工具。CascLib 只负责本地 CASC 解码，WDC5 reader 只接收有界的 byte span，不依赖平台 API 或数据库。
- WDC5 reader 验证 magic 和 version=5，检查 metadata 与所有 section 的位置、乘法结果、长度、分段相加及文件边界。
- 固定记录先支持外置 ID 表；内部 ID、稀疏表、加密 section 如果未实现，明确拒绝而非返回空表。记录 ID 数必须与记录数一致。
- 解析 column metadata 与附加数据大小，识别已知压缩类型 0..5；没有实际 layout 的列不能擅自赋予业务含义。
- 仅输出结构汇总、layout hash、记录数量和 ID 范围等诊断信息，避免输出完整专有数据。复制记录 ID 可解析并验证源记录存在。
- 独立 C++ unit test 构造小型非真实数据 fixture，以断言和错误退出验证报错路径。单独编译工具，不构建完整服务端。

## 4. 接口和验收

同一 CLI `forever_casc_probe <client> <FileDataID>` 完整读取文件，保留 P0 输出，同时输出 WDC5 header/section/column/id 汇总。只有真正通过结构和记录解析时才返回 0。未支持格式/错误数据返回非零。

正向：在真实 71619 Map.db2 复验，输出 layout hash、记录数、field count、section count、记录长度以及有效记录 ID 范围。若 schema 一致，再按 map 的 directory/name 等语义字段选择最小映射。
负向：错误 magic、截断 header、section 区域越界、ID table 长度不一致、超大文件、未知压缩类型、结构不支持。记录通过/失败结果与可复现命令于 verification 目录。

## 5. 后续细化

P1-B：基于真实 Map.db2 元数据，确定目录与地图 ID 等可验证字段；实现实际存储类型的读取路径（原始、立即、common、pallet、pallet-array、signed immediate）。把结果用于最小的地图进入数据路径前，验证实际字段布局、ID/引用关系。
P1-C：按需验证 AreaTable、ChrRaces、ChrClasses、Spell/Item 表；按证据增加 schema，不提前承诺全部布局。

当前未读取目标表的完整文件；任何未证实的实际布局值须在验证后更新本规格。

## 6. 实测修订：部分区段不可读

首次 P1 完整读取真实 Map.db2 返回 CascLib 6002（加密数据块不可读）。不能用填零替代。先独立读取并报告公开表头及 section 描述，定位不可读区段；后续只解析实际可读记录，缺失区段必须显式标识，不计入完整表验收。

### 6.1 71619 表头实测

Map.db2 的 layout hash 为 **0xD43AFAC3**，与固定参考 MapMeta 一致；共 81 条声明记录、26 列、44 字节/记录、3 个 section。flags=4，header IndexField=0，但所有 section 都有每条记录 4 字节的外置 ID 表，因此用 section ID 表验证外置 ID 语义，不强行假定 header IndexField=-1。

| section | 起始偏移 | 记录 | 字符串字节 | 外置 ID 字节 | 可读状态 |
|---|---:|---:|---:|---:|---|
| 0 | 2788 | 75 | 3117 | 300 | 未加密 |
| 1 | 9505 | 5 | 102 | 20 | 加密 |
| 2 | 9847 | 1 | 30 | 4 | 加密 |

先读取 0..9505 的严格可读前缀，解析所有元数据和 section 0 的记录/ID；检查加密 section 的声明范围确实位于文件中，但不访问或补零。对不完整文件返回单独退出码 3，输出已验证记录数量及缺失数。首期只实现已观测的尾部加密区段；若未加密 section 位于不可读前缀之后，应拒绝而不是默默漏读。完整读取仍须返回 0 才算完整通过。

### 6.2 Map 语义字段（P1-B 最小切片）

确认 layout hash 和字段数匹配后，按参考 MapMeta 与 DB2Structure 的字段顺序读取 Directory（列 0）、WdtFileDataID（列 21）及外置地图 ID。验证直接值、位压缩与 pallet 索引范围；读字符串时将 WDC5 相对于逻辑记录区和逻辑字符串区的偏移转换到实际 section 字符串区。仅允许该 ID 对应已读的记录以及实际可读且存在终止符的字符串。以少量起始地图 ID 的 WDT 数据引用为下一阶段地图提取入口；不将未验证或加密的记录输出为地图。

实测 P1-A/B 已完成可读 section 结构与地图语义字段核验，详见 [P1 验证记录](verification/P1-WDC5.md)。
