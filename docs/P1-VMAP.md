# P1-V：现代模型实例、WMO/M2 碰撞几何验证规格

## 目标与证据

实际 tile (map 0,32,48)：WDT MAID 的 obj0 ADT 778028、obj1 ADT 778029，root ADT 778027。已生成隔离的 MAPS 地形产物；但人物碰撞依赖独立模型几何，不能用地形高度代替 VMAP。首个小切片定位真实模型和模型碰撞边界并验证，不立即假定所有模型可生成完整 vmap/mmap。

参考 [ADT object placement 定义](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/adtfile.h)、[读取实现](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/adtfile.cpp)、[M2 header](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/modelheaders.h)、[WMO parser](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp)。保留旧核心提取器与上游署名。

## 设计与验收

1. 读取实际 obj0/obj1 的 chunk，检查 MVER、MDDF/MODF 长度、浮点坐标/旋转与 scale。MDDF 每项 36 bytes，flag 0x40 表示 FileDataID；MODF 64 bytes，flag 0x8 表示 FileDataID。只统计、定位直接 FileDataID，遇到旧版 name-index 记录明确计数而不猜模型。两个 obj 文件分别报告，不混淆 LOD 或重复放置。
2. 选取 obj0/obj1 已定位的少量实际 M2 ID，验证 MD20 header 或 MD21 包装数据及 collision vertices/indices（索引必须落在顶点范围，3 个索引为三角形）。零碰撞三角形可以是合法模型，不能虚构碰撞。初期做样本核验，不遍历全部资产。
3. 选取合法 WMO root，验证 MVER/MOHD 的组数量和 GFID 映射；打开真实 group 文件，验证 MOGP（68-byte header）以及 MOVT 顶点、MOVI/MOVX 索引、MOBR BSP 三角引用的范围。无已确认碰撞语义者不称为可碰撞 geometry。
4. 保留验证实际数值，任何截断、长度异常、非有限坐标或无效索引都失败。禁止把原始模型资产提交到 Git；本阶段不产生 vmtree、vmtile 或 mmap，不声明能参与实时碰撞。

## 后续核心 VMAP 接入

在样本布局验证后，才能按现有 vmap4_extractor/assembler 使用的几何坐标、实例变换、尺度、group/collision flags、模型唯一 ID 和序列化格式迁移完整提取。对碰撞有影响的 WMO doodad set、父子 group 和全局 WMO 单独证据验证。再通过实际地图查询和寻路测试验收，不使用空模型或占位输出绕过检测。

真实样本已验证，见 [P1-V 验证记录](verification/P1-VMAP.md)。

## P1-V2：首个隔离 M2 raw VMAP 模型产物

样本 M2 FileDataID 7549691（0x007332FB）已经读取真实 collision vertices 30、triangle 48。按当前项目 [旧 M2 raw writer](../src/tools/vmap4_extractor/model.cpp) 和 [TileAssembler raw reader](../src/common/Collision/Maps/TileAssembler.cpp) 生成一个 raw VMAP 模型样本。不能直接复用参考项目不同 VMAP 版本的产物。

格式：8 字节 RAW_VMAP_MAGIC（VMAP048\0）、顶点计数、组数 1、root/group/flags=0、bbox padding 与 liquid flags=0、GRP（单分支及 index count）、INDX（uint16 三角索引，沿用当前 writer 的 winding swap）、VERT（实际有限 float XYZ 顶点）。旧 writer 的两次坐标变换在原始模型顶点上抵消，因此输出原始 vertex 坐标、交换每组三角索引的后两项，实例变换另行验证。

仅写入验证目录内新文件 `build-forever-casc/verification/models/FILE007332FB.xxx`，不覆盖现有文件、不提交模型资产。随后独立读取 raw magic/section size/count/winding/index bounds/finite vertices；此结果仅证明 raw 模型布局，不证明 TileAssembler 或世界服已加载模型，更不是完整 vmtree/vmtile。后续验证真实 assembler 与实例位置。

P1-V2 实测生成 VMAP048 raw 模型 744 字节，独立读回 1 group、30 顶点、48 三角形、最大索引 29 通过。未运行 native assembler。
