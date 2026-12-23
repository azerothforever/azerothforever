# P1-V7F2：最后一个大型 WMO 的严格复杂结构与原生装配

## 目标和当前实测

Root 7962574 / MODF 10047：289 个 base groups（全部 modern MPY2），968,432 个 BSP 唯一三角形、879,410 顶点；16 个 group 命中旧 skip flags；2 个 MLIQ、2 个非零 groupLiquid；实际 MODD 6106 条（MOHD 声明 6751），已核验 6069 选中定义、307 种 M2、3785 碰撞/2284 零碰撞实例。上一统计基于 skip flags，未核验 groupName 与 split parent ID。前 7/8 个 root 已原生装配。此阶段先核验实际复杂结构，再原生输出最后一个 root；最终全 tile 与跨 tile registry 单独实施。

## F2A：复杂结构只读核验（文档先行）

- 读取实际 root MOGN（有数据才查）和每个 MOGP name offset/flags/flags2(60)/signed parent index(64)/next index(66)。依据固定 [ForeverCore vmapexport.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/vmapexport.cpp) 与 [wmo.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp)，skip 不可达/antiportal flags 或实际名字 antiportal；flags2 & 0x80 表示 split child，须核实索引在原始 base group 列表范围内且不自指，记录直接父 ID。未经验证的链式或无效引用不能静默输出。
- 对每个 MLIQ 严格取得真实尺寸、height/flags、非禁用 tile 数。已核验 `LiquidMaterial.db2` 0x98E5D7AA 的 Flags 是物理 ordinal 0（[参考 ExtractorDB2LoadInfo.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/extractor_common/ExtractorDB2LoadInfo.h)），VisualOnly=0x2（[参考 MapDefines.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/common/Collision/Maps/MapDefines.h)）。核对 real LiquidType ID/MaterialID/Flags/LVF，视觉液体应在后续碰撞数据中排除，不能伪造水域。
- 依据严格 MODR、MODS/常驻 set0 与已核验 skip 决定选中定义。实际 parent MODF flags/scale、所有被选中定义的高位 mask、实际 split/skip 数、液体数逐项记录；未知 flags 没有证据前不得转换。只读 `--wmo-complex-inventory`，不写派生资源。

## F2B：实际装配验收门槛

F2A 真实数据读回后，单独补充详细真实规格：以完整 289 base group 列表索引计算 split parent ID、按已验证规则过滤组（raw header 数是实际输出组）、保留非视觉 MLIQ 的原始高度及 masks、绝不丢弃未知液体。结合真实选中子 M2，按参考碰撞模型存在性做选择，使用 G3D 严格变换；所有实际无碰撞模型单列。初始限定为单父隔离样本（不将隔离 ID 用在全 tile）。原生 assembler 精确验证全部组与模型网格、液体、父子实例及 BIH，失败报告具体 FileDataID/组与边界，不谎报覆盖。

F2 完成后再设计完整 tile 的确定性跨父 ID Registry 与 785 顶层 M2 合并；世界运行时/地图查询、mmap 和现代协议仍需各自实际验证。所有游戏派生资源均放 Git 忽略的 verification 目录；代码文档按规范提交推送。

## F2A 实际验收

最后 root 的 273 个实际应输出 base group、1 split child、两种非视觉液体，以及 3,785 个内嵌碰撞实例再次核验成功。见[实测记录](verification/P1-WMO-COMPLEX-INVENTORY.md)。本阶段没有输出原生模型。
