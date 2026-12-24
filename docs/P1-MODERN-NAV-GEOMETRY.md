# P1-D5 MTR2 现代寻路输入几何

## 目标与边界

两张真实现代 MTR2 已通过只读地形/多层液体查询，第四图块还有同源原生 VMAP；现代 MMAP 尚未生成。此阶段实现有界几何 adapter，输出可直接对接 Recast 输入的三角形，不生成正式网格、不伪造旧 MAPS，不自行决定液层可通行性。旧 MAPS、VMAP、MMAP 流程不变，后续分阶段处理真实液体分类与寻路构建。

## 设计

- `BuildModernTerrainMesh(grid,tileX,tileY)` 读取已验证 MTR2 的 256 cell。按 y*16+x、source MCVT 145 顶点（9行角点交错8行中心点）构造独立 cell 顶点，保留相同边界重复点，不进行合并和地形/液体上下遮挡过滤。Recast frame = (worldY,height,worldX)，double 计算 worldY=(32-tileX-globalColumn/128)*533.33333，worldX=(32-tileY-globalRow/128)*533.33333，最终 float32；与旧 native GRID_SIZE float32 只允许数值舍入误差，坐标顺序和 y-up 正绕向一致。每个非洞 square 4 face：center,NE,NW；SW,center,NW；center,SE,NE；SW,SE,center。孔洞按原低16/高64 bit，恰好删除对应 4 faces。
- 每个液层独立网格，保持 source layer index、cell/index/type u16/raw、soundbank、coverage、attributes、depth 可从原 layer 索引追溯。保留整矩形原顶点与高度；仅覆盖 bit=1 的 square 构建两条 y-up 正绕向三角形(NW,SE,NE；NW,SW,SE)。不合并层、不删除重叠层或 ground，空覆盖不生成面，不把 type 截断为旧 uint8 NAV flag。所有输入和值边界由现有 layer validator、finite 检查和 tile0..63约束，最大16384 layers、81 vertices/layer、128 triangles/layer；index 固定 u32。
- read-only CLI `forever_liquid_query --mesh file build map tileX tileY WDT root` 读取严格 MTR2；输出 solid 和逐层 model counts、源字段、确定性 FNV-1a64 指纹（LE float32 顶点与 u32 索引，非安全哈希），并实际检验每面索引有效、y-up 绕向为正；提供 bounds。Python 独立从 MTR2 原始字节重建顶点/面和同样指纹比较。既有 source SHA256 仍负责真实数据身份，FNV 仅几何对照。不上载、不写网格文件。
- 合成测试低/高 hole、不同 cell seam、地形在湿面下仍保留、双层重叠及不同 type、空层、非法 tile/area/hole mode/NaN/coverage、具体坐标和 triangle winding。真实两 MTR2 各37120 ground vertices：1(30,12) 无洞65536 ground tris、15 layers/1215 liquid vertices/354 wet squares/708 liquid tris；1(39,33) 2 high hole cells，实际 hole squares 由 bit 计算，114 layers/9234 liquid verts/5592 wet squares/11184 tris。实际每层 fingerprint/type/coverage 与独立计算一致；不假设任何液层语义。
- 编译普通/native CASC，C++/Python、style、原查询回归。记录真实 aggregate，不提交游戏资产。下一步用真实 geometry 与第四 VMAP 设计有界 Recast/Detour 实验生成、经验证的 liquid type 分类和层保真规则；目前不能宣称现代 MMAP 可用或客户端可入场。

## P1-D5 真实独立几何验证

| 图块 | ground verts/triangles | exact holes | ground FNV-1a64 | liquid layers/verts/triangles | type IDs |
|---|---|---:|---:|---|---|
|1(30,12)|37120/65536|0|9099817983811243313|15/1215/708|1319|
|1(39,33)|37120/65456|20|1223732630411533414|114/9234/11184|1240,1250|

两图块现代 MTR2/原 MLQ2 hash 完全不变。普通和 native G3D Release 实际 `forever_liquid_query --mesh` 只读输出由独立 Python 全量重建后精确对照，每一个 source layer 的 type/raw/SoundBank/cell/index/coverage、顶点/三角数量、LE float32+u32 FNV 指纹和 bounds 均一致。全部 face 的索引与 Recast frame 正绕向检查通过，第四图块 20 个真实 high-res hole square 恰减少80 ground faces；未合并或删除重叠液层。保留原 ground 遮挡信息而不猜测液体/寻路分类。CASC2/2、Python56/56、普通和 native Release、style；6 点 MTR2 原查询真实回归通过。

复验：

```powershell
python -B tools/forever-casc/verify_modern_mesh.py
```

所有输出为只读证据，`nav_status=unavailable`；未生成 MMAP，不代表角色已入场。下一阶段在 opt-in 本地实验生成器中适配第四图块经验证的液体类别与 Recast 输入，并验证真实 Detour 结果。
