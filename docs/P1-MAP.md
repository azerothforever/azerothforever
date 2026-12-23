# P1-M：现代 WDT / ADT 起始地图地形适配规格

## 已确认输入

71619 的可读 Map.db2 记录 ID 0：Directory=Azeroth，WdtFileDataID=775971；ID 1：Kalimdor，WDT=782779。详见 [P1-WDC5 验证记录](verification/P1-WDC5.md)。

选择地图 0 中 AC 基线的人类战士出生点作**地形验证样本**：`playercreateinfo.sql` 中 map=0、x=-8949.95、y=-132.493、z=83.5312。按现有 GridTerrainData 的 32 - worldCoordinate/533.33333 计算，WDT tile y≈48、x≈32。这里只验证样本地形，不把旧出生点假定为现代版本的最终出生点。

## 范围

从真实 Map 行得到 WDT FileDataID，通过同一个本地 wowf CASC 连接读取 WDT，再在其真实 MAIN/MAID 表按 x=32，y=48 定位 root ADT。读取 ADT 中地形 MCNK/MCVT，验证 16×16 cell 集合、每个 145 个高度采样点、坐标和高度有限性。显示实际文件 ID、块数量、范围和地形高度区间。

不产生游戏资产提交或伪造 map/vmap/mmap 文件。不做贴图、模型、液体、洞穴、碰撞与寻路转换；这些能力之后按实测逐项实现。

## 格式与实现

- 使用有界 chunk 迭代器：4-byte reversed FourCC + LE uint32 长度，检查读取边界；未知 chunk 可跳过，关键 chunk 重复/缺失/截断拒绝。
- WDT 使用 MVER（本期仅 18）、MPHD、MAIN（64×64，每项 8 字节）、MAID（64×64，每项 32 字节）。MPHD 0x200 表示使用 MAID FileDataID 模式；MAIN flag bit 0 表示存在。目标 tile 必须存在且 MAID root ID 非零。
- Root ADT 读取 MVER 和 MCNK。以 128 字节 MCNK header、索引 ix/iy、基准地形高度（参考现代提取器使用 MCNK 字段 `ypos`，payload 偏移 112）、子块 MCVT 的 145 float 高度相对值为首期读取目标。检查 cell 0..15 不重复、正好 256 个，且每个 MCVT 存在、长度正确、每点与 baseZ 数值有限。
- 参考 [WDT 格式](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/map_extractor/wdt.h)、[ADT 格式](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/map_extractor/adt.h) 和 [参考提取流程](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/map_extractor/System.cpp)。现有 AC WDT parser 使用反序 FourCC，可复用格式证据，不直接复用旧 MPQ 假设。

## CLI 和验收

在现有探针追加可选参数：`forever_casc_probe <client root> 1349477 <map id> <tile x> <tile y>`。如 `0 32 48`，读已核验的 Map 引用、WDT tile 与 root ADT。仍对 Map.db2 加密尾部返回部分状态 3；但 terrain 测试成功时必须明确输出其真实格式和计数。错误数据返回 1，不得生成假地形。

- WDT fixture：正确 1 tile、截断、重复/缺少 chunk 与不存在 tile。
- ADT fixture：256 cells × 145 高度，截断、重复 cell、坏高度；明确拒绝异常。
- 实际目标：Map 0 WDT 775971，tile x=32 y=48 的 root ADT 实际可读取、256 MCNK 块实际点数记录，有限 min/max 高度。
- 之后根据真实 ADT 数据设计水域/洞穴、地图高度插值和核心 maps 文件格式；碰撞 vmap 与寻路 mmap 独立验证。

## 实测修订

真实 ADT 根文件可读、256 个 MCNK 全部存在。初次尝试错误地使用 payload 偏移 104 的坐标作为高度，产生与该地图 world X 位置同量级的负数。经核对 [参考高度转换实现](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/map_extractor/System.cpp) 使用 `mcnk->ypos`，因此高度基准采用偏移 112；fixture 显式让 104 与 112 不同，避免回归。

### 采样点高度插值

在已确认的 tile 坐标中，将世界坐标转换为 128×128 高度网格：row=(32-worldX/533.33333)×128-tileY×128，column=(32-worldY/533.33333)×128-tileX×128。选定 16×16 的 MCNK cell 和其中 8×8 子方格，按现有 [GridTerrainData::getHeightFromFloat](../src/server/game/Grids/GridTerrainData.cpp) 的四个角点（V9）和中央点（V8）组成的四个三角形进行线性插值。输出真实地形表面、高度和 area ID，同时检查低/高精度 hole 标记；该高度不代表 WMO/液体/碰撞有效性。

CLI 可附加 worldX、worldY 两个坐标；坐标必须属于所选 tile。首个验证样本为 map 0 tile 32,48，worldX=-8949.95 worldY=-132.493。AC 数据库中原出生 Z=83.5312，仅用于对比，不强制修改或要求现代地形完全相等。

实际验证通过：[P1-M 真实地形验证记录](verification/P1-MAP.md)。
