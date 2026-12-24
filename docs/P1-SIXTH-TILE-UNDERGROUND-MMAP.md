# P1-D8e 第六地下现代 MMAP

## 范围

71619 Map0(28,28) WDT775971/root777127；源干 MTR2 152616B、37120 vertices、
65440 ground triangles、24真实孔格、0液层，与 ADT独立核验。已验证 native VMAP
66文件1528587B、479实例、64模型，全干。真实 race5 XYZ(1676.7099609375,
1678.31005859375,121.66999816894531)，原生地下 floor121.670418/ceiling128.306152
（parent85944/root712/group1490），LoS clear；表面138.553不作为脚下 ground。

## 设计和验收

- 现有 --modern-terrain 第四/第五实验限定扩展至精确第六（Map0 28,28），新空
  ignored start-collision-0-28-28-modern-mmap，干 MTR2 和实际 VMAP 字节等同复制，
  no maps/empty mmaps，1GiB reserve，禁止 debug/offmesh/非既有Recast settings。
  原生载入固体加地面、必须全干（全部液顶点、液三角面、types均为空），验证 finite 与有效索引；
  生成 000.mmap / 0002828.mmtile。header usesLiquids 按原生成器配置的语义（液体解析开启）
  验证，不代表存在水面多边形；实际应仅 NAV_GROUND。
- 新 --underground-nav-entry-point-0-28-28 精确路径，复用地下实际树、组定位、原生 floor/ceiling；
  不使用表面高度比对、不更改保存坐标。5m 目标选择相对 X-4/Y+3（1672.7099609375,
  1681.31005859375），实际 raw 源组投影下层120.718853（tri1721/2803）、上层132.038927
  （tri2450），+4/+3 无源交点，不使用。重新实际 native 下射线、LocationInfo 和局部净空。
- Detour nearest ground 必须位于各地下原生 floor 的近距离和高度范围，而非屋顶/表面；
  完整 findPath/findStraightPath，验证端点/距离，失败如实调查，必要选择另一个实际源可证明的
  近邻。局部路径不是实际游戏移动或准入。
- 独立 Python 源 raw 三角面投影、MTR2/VMAP/MMAP hash、header、native 目标与路径结果；
  拒绝错误图块/根/非保存候选/重复输出，回归既有5图块、普通/native Release、CASC、Python、
  style 与协议候选。仅提交代码和文档，实际游戏数据仅本地 ignored。

风险：地下地形与地表同一XY但不同Z，Recast可能合并/过滤地下狭窄区域；必须依据实际 native
路径，不人为抬高出生点或捏造路径。真实客户端登录与游戏场景准入仍待独立验证。

## 实际结果

第六 MMAP 实际生成，输入65440 ground triangles、0 liquid tris、116209 combined solid triangles，
所有固体顶点有限/索引合法，原 MTR2 和66 VMAP 文件字节拷贝一致。两个新输出：

| 文件 | bytes | SHA256 |
|---|---:|---|
| 000.mmap | 28 | 0e90547d0fec138d3299b9f7b27b085eae0541bb2ea48b5a9e4edb7812984f07 |
| 0002828.mmtile | 1010440 | 68af211c4c532865c072a7fed76212e9154505bccc2c2b5eefe6c4e10914a60c |

MMAP20/Detour7；usesLiquids=true 表示原生成器未关闭液体解析，并非水面存在。
实际4938 polygons（4938 ground、0 water）、8138 vertices，1个tile。
原始保存坐标(1676.7099609375,1678.31005859375,121.66999816894531) 与实际 floor121.670418、
顶面128.306152一致，MTR2地表138.553391不用于地下候选的高度判据。
新的5m目标 (1672.7099609375,1681.31005859375) 原始三角面1721/2803 floor120.718853、
2450顶面132.038927；实际 tree floor120.718849、ceiling132.038925、同 parent85944/root712/group1490、
垂直LoS clear。

真实 Detour 结果：

- start nearest (1676.70996,1678.31006,121.694336)，距实际地下 floor约0.023918m。
- target nearest (1672.70996,1681.31006,120.879311)，距实际地下 floor约0.160461m。
- 完整3 poly/2 point路径；与原始几何及地下 native floor/LocationInfo 独立比对通过，
  nav_status=verified_local，not_entry_authorization=true。未验证生产场景准入或真实客户端登录。

命令（仅本地隔离根）：

    mmaps_generator.exe 0 --tile "28,28" --modern-terrain --threads 2 --silent --config <exact-sixth-modern-mmaps.yaml>
    python -B tools/forever-casc/verify_underground_navigation.py

重复生成、错误图块/目录、NaN、表面 Z、非保存候选均拒绝，产物 hash 不变。native Release、
CASC2/2、Python74/74、协议候选1/1、style、第四第五现代MMAP、前三候选、完整原始pilot回归通过。

至此六图块的8/8实际出生候选均已完成实验性本地地面/静态/局部寻路验证；
第六地下组保留原Z，5m路径真实通过。这是 P1 局部数据里程碑，不意味着全图、正式协议或
完整游戏已完成；后续 P5-B3 将已有的真实地形、WMO 地下 floor 与路径证据纳入 fail-closed
候选分类，仅作为本地数据证明，不从客户端数据授予授权。
