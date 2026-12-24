# P1-D7d 第五图块现代 MMAP 实验

## 范围与源闭合

71619 Map1(30,12) WDT782779/root784305；D7c native 97文件1605041 bytes、617实例，
四组真实 WMO type13、水面高度和 flags 闭合。MTR2 159623B，37120 ground verts、
65536 ground tris、0 hole square、15液层1215顶点/708三角面；实际 LiquidType1319 SoundBank0。
原生 VMAP loader 另外加载 WMO 265 顶点/150湿格300三角面，
type13 & 3 = 1 → NAV_WATER（既有 TerrainBuilder）；合计1480液面顶点1008三角面，
所有类型为 NAV_WATER。严格验证真实类型、顶点有限、索引范围、完整源拷贝、禁止以旧 MAPS
表示多层液体。

## 设计与迁移

- 复用 D6 --modern-terrain opt-in，仅允许第四或第五精确图块。第五使用独立新空
  start-collision-1-30-12-modern-mmap，MTR2和97 VMAP 与 D7c 字节一致；
  mmaps 空、无 maps、1GiB reserve，不允许 overwrite、offmesh、debug、非验证配置。
- TileBuilder 直接使用已加载现代地形、全部液体和 VMAP，普通路径不变；仍按 verified
  Recast settings（60°/radius2/height6/climb6、2000/80、1.8、1-2线程），输出001.mmap、
  0011230.mmtile，Detour 7/MMAP20。必须真实输出才能报告成功。
- 原生 runtime 精确第五出生候选 10311.2998046875,832.4630126953125,1326.4100341796875，
  原 MTR2 1326.40686 area188、0液层、无洞；实际邻近 +4X,+3Y 源1326.38 area188无洞。
  验证 nearest ground、projection、实际可达路径完整、路径端点，所有失败如实记录。
  局部路径不是入场许可。原第四和前三模式保持可复现。
- Python 独立对比源、MTR2/MLQ2、VMAP输入、实际 MMAP header/hash、Detour 候选与路径、
  四组 WMO 液面证据；错误目录/图块/coords/overwrite拒绝。
- C++ native build、CASC2/2、Python、style、协议候选、原 pilot/前图块回归；
  只提交代码与文档，实际游戏数据留本地 ignored。

风险：Recast 的坡度/水面栅格化或 WMO 湿格存在投影误差；不可删除图层或放宽现有配置来伪造
成功，若路径无结果需保留真实失败及下一步证据。仍未真正登录客户端。

## 实际结果

D7d 生成成功，输入65536地面三角面、708 MTR2 liquid三角面、300 WMO liquid三角面；
合计1008液面三角面、130008 combined solid triangles。每个液体三角形索引留在其来源区间，
全 NAV_WATER，所有液体顶点 finite。实际输出两文件：

| 文件 | bytes | SHA256 |
|---|---:|---|
| 001.mmap | 28 | 237fbfc671e692043b28bbbc3dfecc261e42be1a40f2f8ce27430d2e1652dcb7 |
| 0011230.mmtile | 1130660 | 1eeecef9f4a770b698a6a51b61b4f65b375fc4a42a052e21437bcb6bbd6e29b7 |

MMAP20/Detour7、usesLiquid true，1 tile、5671 polygons（5610 ground，61 water）、9709 vertices。
真实候选最近地面 (10311.2998,832.463013,1327.1377)，距离0.727661133m；
实际 5m目标 (10315.2998,835.463013,1326.38) 源地面区188/无洞，投影1326.87793，
完整局部路径1 poly/2 points。静态无hit、LoS clear、四组 WMO 液面再次独立核验通过。
原 MTR2 和 VMAP 副本不变，未创建旧 MAPS；错误图块、错误根、重复输出均拒绝。
五个 native 图块覆盖7/8候选的地面/静态/局部寻路；唯一未闭合 race5 是原坐标与现代源地面相差
16.883m，不能伪造或自动迁移坐标。仍 not_entry_authorization=true。

生成：

    mmaps_generator.exe 1 --tile "30,12" --modern-terrain --threads 2 --silent --config <exact-fifth-modern-mmaps.yaml>
    python -B tools/forever-casc/verify_modern_navigation.py --fifth-tile

native generator/runtime Release、CASC2/2、Python65/65、协议候选1/1、style通过；
第四 MMAP 5990 poly、原 pilot 5442 poly/2poly路径及前三图块候选保持。
