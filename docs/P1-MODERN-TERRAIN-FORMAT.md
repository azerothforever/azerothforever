# P1-D3 现代地形与多层液体组合格式（MTR2 v1）

## 背景和目标

P1-D1/D2 确认 Map1(30,12) 和 Map1(39,33) 真实源数据包含多层 MH2O；起点方格没有液层，并不表示整图干燥。旧 MAPS 不支持完整多层液体或不可降级的高分辨率洞，严格拒绝逻辑不变。设计独立实验性 MTR2 文件（.mterrain），同时保留 256 个 MCNK 的地形与全部原 MLQ2 液层，供只读验证和未来现代运行时适配，不提供客户端入场授权、不写入正式地图目录。

## 数据流与格式

- 在 ReadAdtTerrain 增加可选的现代地形目的地，和旧 TerrainGrid/独立液层目的地互斥。现代目的地内含 cell[256]、MFBO、全部 MLQ2 层；复用现有严格 MH2O 解码。MCNK 按 y*16+x 存储原 area uint32、原洞模式（0=低分辨率，1=高分辨率）、原 U16 或 8 字节 hole bits、145 个 absolute float32 MCVT height（原顺序，不把共享边界合并）。MFBO 只允许空或 36 bytes，重复拒绝。旧 MCLQ 未支持时仍拒绝；本阶段只接受有真实非空 MH2O 的图块。
- MTR2 v1 little endian 固定 40 bytes 头：magic MTR2、u32 version=1、build=71619、map、u16 tileX/tileY、u32 WDT/root、cellCount=256、flightBytes=0/36、liquidBytes。紧接 256 条固定 596 bytes：u32 area、u32 holeMode(0/1)、u64 holeBits（low mode 高48位必须为0）、145 float32 heights。然后原 MFBO payload，随后规范 MLQ2 v1 全部字节；不允许截断、尾部数据、未知版本、伪造 WDT/root、NaN/Inf、非法 holeMode/低洞位。最大容器 8MiB。MLQ2 identity 与外层完全相同，内层复用 ReadLiquidLayers 的严格校验。无压缩、无新依赖、无 SQL。
- 使用原 ADT 4 个三角形/中心点的插值与对应原洞位判定，现代 read-only query 仅返回 area/height/hole 和已有 QueryLiquidLayers 的所有覆盖层。保留逐 cell 值，不自动平滑高度、不修改位置。原 legacy grid 路径不接受现代文件。
- D3a：实现源采集、MTR2 序列化/读回、地形采样 API，合成完整 ADT 与不同 hole mode / area / MFBO / MLQ2 roundtrip；验证错误身份、NaN、截断、尾部、洞位、边界拒绝以及原 CASC 回归。
- D3b：添加仅限两个已验证真实身份的本地 .mterrain 输出（WDT782779/root784305 tile1,30,12；root786440 tile1,39,33），严格新文件不覆盖，来源只读，容器最多8MiB，独立 Python 解析和真实 source ADT point + MLQ2 exact bytes 校对，native read-only query。原旧 MAPS strict 拒绝仍通过。真实资产仅 ignored verification 目录。

## 验收与后续

格式保留 37,120 个有限 float32 地形高度、256 个完整 area/hole cell、原 MFBO 和所有液层/洞位信息；负例失败不写输出。普通和 native CASC Release 回归、C++/Python 测试、style；仅提交代码与文档，记录真实大小/hash/候选点证据。生产世界地图和寻路接入需单独验证；没有真实客户端认证或玩法成功声明。

## D3a 实施与合成验证

实现独立 ModernTerrainGrid/Cell 源采集、MTR2 v1 serializer/reader、与原 ADT 共享四三角形插值采样；对 256×145 真实顺序高度、32 位 area、两种洞位、MFBO、完整 MLQ2 payload 做结构和身份检查。合成 ADT 使用高分辨率单格洞、低分辨率 2×2 洞、70000 area、36 bytes MFBO 和原多层液体，精确 roundtrip 与源候选点比较通过；错误 identity/版本、洞位、NaN、截断、尾部、内嵌液层身份及旧 MAPS 拒绝均验证。普通 CASC Release、native G3D Release 编译成功，CASC C++ 2/2，既有 Python49/49，C++ style 全通过。尚未真实图块导出；下一 D3b 增加固定身份 CLI 与真实源独立验证。
