# P1-D8b 第六图块实验性 raw 碰撞

## 范围与依赖

仅71619 Map0(28,28) WDT775971/ADT777127/777128/777129；D8a 已证实原 race5 保存坐标
(1676.7099609375,1678.31005859375,121.66999816894531) 位于 parent85944/root110650、
group110655 AABB，地表高度差16.883m，但仍无真实 floor 证明。依赖精确 CASC source plan 和
既有 ExportDryCollisionTile、raw VMAP048，输出新空 ignored start-collision-0-28-28-raw。

| 父 | 根/真实组 | declared/actual | set0+selected | 选中/碰撞 |
|---:|---|---:|---:|---:|
|85944|110650/110651..110655|179/179|0:0..107|108/17|
|97833|106800/106801..106802|85/85|0+1:0..18|19/6|
|140627|106695/106696..106697|138/118|0:empty|0/0|
|70052623|111551/111552..111563|91/91|0:0..90|91/57|
|70052625|106803/106804..106809|105/105|0+1:0..57|58/24|

所有 rootFlags5/parentFlags12/scale1024，27 groups 全干并有BSP；全部实际598定义 MODS
并集与保留组 refs 完整，只有 106695 宣称138/实际118，20缺失不补造，已选 set0为空。
既有通用 plan 仍报告1 blocked parent；本阶段仅在精确实际组、MODS、refs、空选集重新验证后
允许原有 raw 机制导出真实 WMO 几何，禁止无限制放宽通用 dry 导出。

## 实施

- 新显式 --sixth-collision-tile-output，旧 dry/fifth 模式不接受此次图块。
  摘取642 M2 source/70 models，370 collision；5WMO，276 selected/104 collision，源模型
  union102，预计479碰撞实例。27组按各自原 BSP 索引输出，无液体，不生成旧 MAPS/MMAP。
  将 set0 与 selected set 并集严格核验为 0..selected-1（空集允许），不得丢 set0 的碰撞子项。
- 所有数据和模型、注册表在内存闭合后才写，原始客户端只读，目标必须新空精确目录，
  保持1GiB磁盘reserve；独立 Python 核验 direct/embedded/WMO、BSP三角面、实际 refs/set,
  106695不补造、真实父坐标变换和边界，错误目录/模式、重复输出拒绝。
- 普通/native Release、CTest、Python、style，既有第四、第五及原始 raw 回归。
  本阶段不需要生成 MTR2 或移动出生点；下一阶段 native VMAP 实测下射线和 group membership。
- 只提交代码与开发文档，实际游戏资产永不提交/上传，未授权进入游戏世界。

风险：地下 WMO 内部含多个高度层，AABB 和碰撞源闭合不足以判断脚下可站立位置；必须使用
实际保存坐标附近的 native 下射线/上射线、LocationInfo 和 LoS，不拿现代地表高度替代。

## 实际结果

第六 raw 实际导出479实例（370 direct、5 WMO、104 embedded），64有碰撞模型，
34659唯一模型三角面，66文件693165 bytes，source2705782 bytes。全部27组逻辑 ID、BSP计数、
顶点数、原局部边界及5父 raw 变换/边界均与实际源独立匹配；root106695实际118定义
闭合并且空 selected set 不生成任何 embedded。保持原 plan blocker（shortfall20）。

- dir_bin SHA256: 8b9599e4bd207988cfe201d7e1164043b83de4a427171ae6644b617e07d63a43
- registry.json SHA256: c6e615c7061d0fb06f5163a9ffcae5e8a3da549045c61a22bf2d60c7b5804af0

### 实际原始碰撞三角面垂直投影

唯一候选 root110650 / group110655（逻辑1490）的 raw BSP 索引与几何已核验。
用实际保存点逆变换的局部 XY，通过重心坐标独立求所有穿过竖直线的真实三角面：

| raw 碰撞三角面索引 | 世界 Z |
|---:|---:|
| 1694 | 121.670416348 |
| 2431 | 128.306157695 |
| 2879 | 121.670416348 |

实际下层面与保存 Z121.669998169 相差约0.000418m；上层面离下层面约6.636m。
这是直接的实际 raw 几何证据，解释了现代地表138.553与地下位置的差异；不等于原生树
碰撞、可站立/移动或入场的确认。D8c 必须在实际 VMAP 测量 floor、ceiling、LocationInfo、
LoS，不抬高保存点至地表，不修改 SQL。

    forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 0 28 28 1676.7099609375 1678.31005859375 --sixth-collision-tile-output <exact-new-raw-root>
    python -B tools/forever-casc/verify_dry_collision_tile.py build-forever-casc/verification/start-collision-0-28-28-raw --sixth-tile

普通/native Release、CASC2/2、Python69/69、C++ style通过；第四544和第五617 raw hash、计数
回归通过。一般 dry 模式对第六、第六模式对第五和重复输出均退出1，66文件 hash 未改变。
未生成第六 native VMAP/MTR2/MMAP，无入场授权。
