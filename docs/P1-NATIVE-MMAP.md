# P1-V9B：原生导航网格与寻路验证

## 基线与目标

实际客户端 1.60.1.71619 的 Map 0 tile (32,48) 已由 P1-V9A 验证原生地形和 VMAP 碰撞。保持原有 Recast/Detour 及地图格式，不另写导航算法。通过现有 `mmaps_generator` 读取实际 MAPS v9 和 VMAP 4.8，输出原生 MMAP 后以核心 `MMapMgr` 和 Detour 验证。

## 开发与验证步骤

1. 为验证创建独立 ignored 数据目录，复制 `maps/0004832.map` 和已核验完整 `vmaps` tile/tree/230 VMO 文件，不写游戏客户端或仓库跟踪目录。使用现有 `mmaps-config.yaml` 默认参数与相对 `dataDir: ./`，在此目录运行 `mmaps_generator 0 --tile 32,48 --threads 4 --silent`。留存 stdout 和文件长度/hash。原生 `TerrainBuilder::loadMap` 使用 (tileY,tileX) 文件命名，`MapBuilder::buildTile` 的 VMAP 输入交换轴；输出预期 `mmaps/000.mmap` 与 `0004832.mmtile`。缺少邻接 tile 边界数据不代表完整世界验收。
2. 扩展当前 `forever_runtime_probe`，可选第三实参验证 MMAP，使用 core `MMapMgr::LoadNavMesh`、`LoadTile`、`CreateNavMeshQuery`，通过独立进程当前目录或最小配置提供 DataDir。校验至少一个载入的非空 Detour tile、有效 polygon 和带 NAV_GROUND flag 的网格。使用 `PathGenerator` 原生 (world y,z,x) 映射，选择 spawn 附近两个不同实际采样点（预期起点 -8949.95,-132.493，地形 83.53，终点附近至少数码）。只允许小范围搜寻 nearest poly；以真实坐标验证位置、路径非空不截断、起终点都到达和 `findStraightPath`，不能用虚构 poly 或忽略负结果。若 spawn 附近实际几何不支持路径，记录并选择经原生地形/碰撞验证的实测区域。
3. 原生构建成功后，记录生成文件、导航网格数量、真实路径点、测试日志，更新 DEVELOPMENT 和 README。原 native/standalone CTest 各通过。不得宣称完整世界或客户端登录已支持。

## 后续

P1 继续需要全图资产流水线和现代运行时 DB2；可并行推进 P2 的认证/Realm/数据库设计及版本证据，避免单图块验证成为认证开发的阻塞。认证不绕过客户端安全校验，不修改客户端。
