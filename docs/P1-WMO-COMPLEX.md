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

## F2B 真实装配规格（F2A 后固定验收数据）

- 实际 7962574/10047 的 parent flags=12、单位比例。全部 289 base group 中 flags 排除 16，名字排除新增 0；输出 273 个 group，864,177 顶点、955,905 唯一 BSP 三角形。保留 all-base 原序号，split child index 280 原始 GroupWMOID 0，直接父 index 279 的 85904，写 raw group header 时定向替换为 85904。原生组数量按有效输出而非 root 声明，严禁将 LOD 当 base 或空占位。
- MLIQ 7964807: LiquidType 13、Material 1 flags=1、5×5 格及 36 高度；7964878: LiquidType 1344、Material 130 flags=1、97×142 格及 14,014 高度。两者均非 VisualOnly，原始 flags/高度逐项保留；其余 group 不应有实际 LIQU。若实际类型、flags、grid 与 F2A 证据不符则拒绝。
- 6069 选中定义 / 307 种 M2，3,785 碰撞、2,284 零碰撞。真实 MODD flags mask=0x30，其游戏语义未建立；仅 7962574 样本参照固定 ForeverCore `ExtractSet` 对所有实际选中非零 bounding mesh 做碰撞转换，无其它未知位放宽。使用已验证 G3D 原始父+子变换、隔离 ID=0x80000000+MODD index（只测试该 parent）。
- Native-only `--wmo-complex-output <empty-verification-directory>`；全 289 group 严格读取，实际有效组过滤规则与 F2A 一致，校验真实 LiquidMaterial ID 后写 raw LIQU。`SerializeRawWmo` 仅在明确复杂样本模式启用 skip/split 修复；之前单组/干多组验证路径不变。独立 mixed verifier 比较所有原生组/顶点/三角索引/BIH/liquid 与 raw，额外确认 273 组、3,786 实例、955,905 父三角形、split 85904 的继承和两份真实液体数据。
- CTest 增加 synthetic skip + split 继承（保留 base index）测试，无效 parent 拒绝测试；此前 7 root 样本仍可用。装配与精确读回成功后再标记 8/8 root；全 tile 的 ID registry、地图 runtime 与现代协议继续独立验收。

## F2B 实际验收

最后大型 root 已真实装配，273 组、3,786 实例、179 模型及两个非视觉 MLIQ 精确读回。见[实测记录](verification/P1-WMO-COMPLEX-ASSEMBLY.md)，下一阶段完整 tile 合并与运行时验收。
