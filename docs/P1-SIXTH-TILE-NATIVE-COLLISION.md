# P1-D8c 第六图块地下原生 VMAP 验证

## 范围

仅 build71619 Map0(28,28)，WDT775971/root777127/objs777128/777129。D8b 479 raw实例、
64模型、34659个唯一模型碰撞三角面，66文件693165B；源组110655（逻辑1490、root712、
父85944）原始碰撞三角面真实下层121.670416348、上层128.306157695，原保存点
XYZ(1676.7099609375,1678.31005859375,121.66999816894531)，地表138.553（非候选脚下地面）。
不得修改保存坐标或数据库。此次只验证原生静态地下空间，暂不生成 MTR2、MAPS 或 MMAP。

## 实施和依赖

- 使用仓库原生 vmap4_assembler，精确已核验 raw 目录 → 新空 ignored
  start-collision-0-28-28-native/vmaps。保留源 raw 全文件指纹，1GiB reserve。
  精确64 .vmo+000.vmtree+000_28_28.vmtile；独立逐模型 mesh、组逻辑ID/边界、变换、树引用。
- 新独立 --underground-entry-point-0-28-28 仅实际保存候选和精确隔离目录；无地图/寻路
  文件。使用 Native StaticMapTree load(Map0,28,28)，479实例。以实际保存 Z+0.5 为起点
  下射线至 Z-2、上射线至 Z+10，getHeight、GetObjectHitPos、GetLocationInfo 实际返回；
  验证父85944/root712/group1490 并比较目标 GroupModel 本地射线与整树。
  下/上层期望分别与真实 raw 投影相符，测头顶净空和 Z+0.5..Z+2.0 LoS。
  因浮点量级约0.0004m，不从保存 Z 之下直接向下检测来误判。
- 独立 Python 比对源 ADT/SQL 保存点与原始三角面/原生模型数据、实际 native 结果，错误根、
  NaN、非候选及错误文件均拒绝；不使用旧地表高度 gate，也不授予场景入场或真实登录。
- native Release、CASC CTest、Python、style、协议候选及已有第二到第五图块/原 pilot 回归。
  只提交代码和文档；实际客户端数据永不上传。

风险：地下组多层结构可能由 M2 或其他组遮挡，不能将源 raw 投影当作原生整树结果。
若原生射线不一致如实报告，后续不伪造寻路。若通过，D8d 提取独立现代 MTR2、
D8e 实际 MMAP 与地下 floor-conditioned 路径。

## 实际结果

native assembler 退出0，66 VMAP 文件1528587 bytes（64模型+tree+tile），原 raw 66文件 hash 不变。
全部479真实实例、边界、树引用、34659唯一模型三角面、逻辑 root/group 独立核验一致。

| 文件 | bytes | SHA256 |
|---|---:|---|
| 000.vmtree | 9009 | 812ab983c32a099358d88a89325f031a6296a81876d643416a5a4d17ad0f9e0e |
| 000_28_28.vmtile | 41206 | 4ce7b7ae57245889b75d48806dea030d35bbdc30223e14fd52aa50a50eec0bb8 |

第六实际候选原生结果（仍保存 Z121.669998169）：

- tree getHeight=121.670418，down hit=121.670418，LocationInfo ground_Z=121.670418，
  独立原生 GroupModel 下射线=121.670418，唯一父85944/root712/group1490；
- tree ceiling hit=128.306152，同组上射线=128.306152，净空6.63573456m，
  从 Z+0.5 到 Z+2.0 垂直 LoS clear；
- 与真实 raw 下层121.670416348/上层128.306157695一致，与保存坐标脚下实际地面误差
  约0.00042m，明确解释了现代地表138.553的16.883m差异。保持原保存坐标不修改。
  实验性静态地面证据已闭合为8/8候选，局部寻路仍7/8。未授权玩家入场、未实际登录。

命令：

    forever_runtime_probe.exe --underground-entry-point-0-28-28 <exact-native-root> 1676.7099609375 1678.31005859375 121.66999816894531
    python -B tools/forever-casc/verify_underground_entry_collision.py

实际 NaN、其他 XY、将 Z 替换为地表、错误图块目录均拒绝；原生 VMAP 文件 hash 不变。
native Release、CASC2/2、Python71/71、协议候选1/1、style通过；第四+第五现代 MMAP、
前三候选及完整原 pilot 运行时回归通过。无旧 MAPS/MTR2/MMAP 写入。

下一阶段 D8d：源 ADT 454788B / 256MCNK / 37120高度 / 3个 highres hole cell、
0液体（MH2O 层0，legacy liquid0）。现有 SerializeModernTerrain 与 ReadModernTerrain
强制非空 MLQ2；需要以显式零 liquidBytes 表示真实无液体，独立 MLQ2 仍严格非空，
不允许截断有液体的第四/第五输入冒充干图块。精确第六源输出 MTR2，保留每个 highres
孔，native C++/Python 现代 mesh一致。D8e 再创建六号现代 MMAP，并以已验证的地下 floor
而非地表高度检查候选与局部路径。
