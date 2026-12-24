# P1-D7c 第五图块原生 VMAP 与 MTR2 静态候选

## 范围和依赖

D7b raw Map1(30,12) 617实例（434 direct、2WMO、181 embedded）、95模型、38258三角面、
150湿格/56干格；原始源及材料证据已核验。使用现有 vmap4_assembler 从精确 raw 生成
独立 ignored start-collision-1-30-12-native/vmaps，原 MTR2 159623B 字节等同复制，保留
原 raw 文件 hash，1GiB 磁盘 reserve。输出仅95 .vmo、001.vmtree、001_30_12.vmtile。
不生成旧 MAPS 或 MMAP，不授予入场。

## 实施

1. 原生 assembler 生成后，独立检查所有模型、transform、bounds、树引用和四组 LIQU
   高度、flags 与源 raw 全字节匹配。保留已验证的第四和前三图块。
2. 复用 native --modern-entry-point 模式，新增精确第五图块的显式命令。要求固定验证根、
   真实 candidate float32 XYZ(10311.2998046875,832.4630126953125,1326.4100341796875)、
   exact MTR2、617 实例和完整目录。MTR2 采样 area188、hole=false、合法地面高度；10m 静态
   ray 与垂直 LoS 实际返回，不发明静态碰撞。仍 nav_status=unavailable。
3. WMO 138950 的四个湿组按源组顺序，用原生 GroupModel 在首个湿格/干格中心查询；独立
   从原始 LIQU flags 与高度插值验证湿格，干格必须拒绝。实例变换查询与局部模型相符。
   这证明局部 WMO 水面机制，并不声明出生点在 WMO 水中或真实场景登录成功。
4. Python 独立源 ADT、MTR2/MLQ2、raw/native、运行时输出与 hash 核验，拒绝错误根、
   NaN、其他图块/其他坐标及错误拓扑；保持第四/前三原验证，普通/native编译、CTest、Python、style。

风险：原生 VMAP 只能表示已闭合的旧格式可表达子集；第五图块地面多层仍须使用 MTR2 而非旧 MAPS。
后续 D7d 生成仅实验性现代 MMAP，场景准入另行验证。

## 实际结果

native assembler 退出0，隔离目录共97个 VMAP 文件、1605041字节（95模型、tree、tile）；
全部617实例的变换、边界和树引用及38258唯一模型三角面与 raw 对照通过；四组 native LIQU
完整原高度与 flag 字节相符。原 raw 97 文件 SHA256 集合不变，MTR2 exact copy。

| 文件 | bytes | SHA256 |
|---|---:|---|
| 001.vmtree | 12549 | 34e8f4c34049f487d6634ea5dbdccc321414fd8df5ace030e10c5aa38b8fc822 |
| 001_30_12.vmtile | 53074 | fc1e7dc022bb6aa260ba67572f40354142294ebed5f2973ab914f37cd2761619 |

真实候选 MTR2 height1326.406860 / area188 / hole=false / 0液层，源 height1326.41；
10m 静态射线无命中，垂直 LoS clear。四个实际 WMO 液体查询均为 type13，首个湿格
高度经源独立插值、父实例 yaw65 变换比对通过，首个干格（均 index0）拒绝：

| 源组 | native group ID | 湿格索引 | 局部液面 | 世界液面 |
|---:|---:|---:|---:|---:|
| 111107 | 1607 | 1 | -5.23607731 | 1325.86072 |
| 111108 | 1608 | 1 | -4.99552155 | 1326.10132 |
| 111109 | 1609 | 5 | -20.0563965 | 1311.04041 |
| 111112 | 1612 | 1 | -6.00978374 | 1325.08704 |

命令：

    forever_runtime_probe.exe --modern-entry-point-1-30-12 <exact-native-root> 10311.2998046875 832.4630126953125 1326.4100341796875
    python -B tools/forever-casc/verify_modern_entry_collision.py --fifth-tile

真实错误图块、错误目录、NaN、同图块其他坐标拒绝。native Release 编译成功，CASC2/2、Python64/64、
协议候选1/1、style、前三及第四 MTR2/VMAP/MMAP、完整 pilot 运行时回归通过。
目前7/8候选地面与静态碰撞完成，6/8有局部寻路，仍未入场或真实登录。第五图块 nav_status=unavailable。
下一步 D7d 使用现代 MTR2 37120地面顶点/65536地面面、15液层1215顶点/708液面，再从原生
WMO 加入265液体顶点/300湿格三角面，合计1480液体顶点/1008面。类型1319 SoundBank0，
WMO13 & 3 = 1 为既有 TerrainBuilder NAV_WATER；必须检查实际输出所有类型、坐标与面索引，
不能把湿根误认为 dry，也不能伪造导航结果。
