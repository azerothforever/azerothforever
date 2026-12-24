# P1-D6 第四图块现代 MMAP 隔离实验生成

## 目标

MTR2 → Recast frame 的完整地形、真实洞位和分层液面几何已独立核验。Map1(39,33) 亦具有完全匹配的原生 dry VMAP。下一步使用现有 Recast/Detour 工具链，添加严格 opt-in 现代单图块路径；不写旧 MAPS，不删液层，不直接进入正式世界目录。只报告实验寻路结果，不能视为真实客户端入场授权。

## 分类证据与约束

- 本地 71619 LiquidType.db2 layout 0xD1ECEEC9/21 fields 的 `ReadLiquidType` 得到 MaterialId 与 field3 SoundBank；此前真实 MTR2 源查询确认 1240、1250（此图）与1319（另一图）SoundBank 均0，且原 MLQ2 每字节保留。现有旧源码 map_extractor/adt.h 明确 LIQUID_TYPE_WATER=0，System.cpp 依据 SoundBank 标记 MAP_LIQUID_TYPE_WATER，TerrainBuilder 再映射 NAV_WATER=0x08。仅对此两已验证的第四图块 type1240/1250、SoundBank0 实验映射 NAV_WATER，不将现代 type id 截断、不假设其他类、水下行为或 deep 规则。最终 Recast span/poly 是有损导航表示，不等同原 MTR2 多液层。MTR2 与原始 layer geometry 继续保留全部叠层/height/depth/attributes。
- 真实输入固定 Map1(39,33) / WDT782779 / ADT786440，MTR2 205658B SHA256 47ae9079417f8ae5c7857112e5bfd641a4e1765df5db80ad7f8077523f8843cd。ground37120 vertices/65456 triangles（20 holes）、114独立 liquid layers/9234 vertices/11184 tris；native VMAP 544 placements/162 models，tree/tile 精确 hash。没有 wet WMO（原 dry计划1父短缺明确闭合，未补造）。
- 只允许新本地 ignored `start-collision-1-39-33-modern-mmap` 独立根，不存在 maps，复制精确 MTR2/VMAP 后创建空 mmaps，至少1GiB reserve。单图块、1或2 threads、silent、skipLiquid=false、debug=false、无 offmesh links；严禁全图、多图块、旧文件重用或覆盖，不生产部署。使用现有 Recast 默认/明确匹配的 map config，记录参数。仅编译 FOREVER_CASC_TOOLS 时启用新 mode，普通 generator 既有路径不变。

## 方案

1. 在工具的 opt-in 构建上链接 forever_wdc5，添加明确 `mmaps_generator 1 --tile 39,33 --modern-terrain --config <config> --threads 2 --silent`，启动前校验路径和 map/tile/identity、MTR2 结构、几何计数、完整允许 type/SoundBank，拒绝其它目标或已有输出。普通不开 FOREVER_CASC_TOOLS 构建须拒绝新参数而不是影响既有行为。
2. 复用 MapBuilder/TileBuilder 现有 buildSingleTile/buildMoveMapTile，简洁方式是 opt-in PathGenerator 预载经验证的 `MeshData` 并传递给可选的单图块输入参数，已有 legacy 分支照常 loadMap。现代模式不调用 legacy loadMap，直接使用原现代 ground 与所有独立液面，逐层 append 顶点/索引与显式 NAV_WATER；原 native loadVMap 继续加载 static model geometry。不得无视 VMap load 失败，不拼接虚构邻图/虚构 offmesh connection。保留既有 Recast instrumentation/config，明确边界为单图块。
3. 原工具通过 VMap 发现 map/tile，现代模式跳过旧 maps 目录检查、仅允许 exact 第四图块；生成的原生 mmap/header/tile 必须实际存在且可读，报表校验尺寸/hash/header、poly nav flags、液体输入数、失败时不得当作成功。仅隔离实验文件，不提交。
4. 原生 runtime probe 新固定现代寻路模式，仅该现代实验根可加载 MTR2+VMAP+MMAP，复用现有 Detour nearest（NAV_GROUND）和有界本地点查询，真实 race2/8 候选 XYZ(-618.518005,-4251.669922,38.717999) 地形/静态证据仍匹配；报告实际 ground/water flags，最近点/距离及有界局部路径结果，失败如实记录。MTR2 原 liquid/holes 不变，不宣称正式移动授权。原第四 static-only 与前三 legacy modes 回归，拒绝错误身份、非计划 tile、覆盖、非 opt-in、NaN。
5. 普通/现代 Release、CASC C++/Python、入口候选、style；真实产物与导航结果只记录统计、hash，原 MTR2 和 native VMAP 文件 hash 不变。新版实验成功才考虑第五图块（四个真实液体 WMO group 仍待证据），不扩大到全图。

## 验收

现代第四图块直接由 MTR2 及原生 VMAP 进入 Recast/Detour，绝不通过生成旧 MAPS。以实际现代 MMAP 结构与 Detour 空间查询验证成功，不用地形/静态结果替代寻路。实验生成保持原输入数据与边界；完整现代客户端入场和玩法仍另待验证。

## D6a/b 实验生成及真实 Detour 证据

实际只从新隔离 root `start-collision-1-39-33-modern-mmap` 读取精确 MTR2 与 VMAP，输入 65456 ground triangles/11184 liquid triangles，合并原生 dry VMAP 后 112022 solid triangles，所有液面按经验证的 1240/1250/SoundBank0 分类为 NAV_WATER，未删减 source layers。并未创建旧 maps。单图块 25×25 subtile 参数（2000/80 vertices，cs/ch≈0.266667，walkableSlope=60/radius2/height6/climb6），原生成器 Recast/Detour 实验成功。

| 文件 | bytes | SHA256 |
|---|---:|---|
| 001.mmap | 28 | 81e34d4242f168a4003b1316801870f0f0f49dbc1d5d696ed0b016205373787e |
| 0013339.mmtile | 1184068 | 7434bf72c63c4a55d920f4f5f36fa415aaf49d8bd1fc8e6d669a65e6b8dfa569 |

MmapHeader version20/Detour7, useLiquids=true，1 tile，5990 polygons/10258 vertices（5150 ground、840 water），native LoadNavMesh/LoadTile 成功。真实 race2/8 候选旧坐标(-618.518005,-4251.669922,38.717999)，源 ADT height38.7179/area363、modern height38.7179413/holefalse/liquid0、native static nohit/vertical clear；NAV_GROUND nearest(-618.518005,-4251.66992,38.916729) 距0.198730469。实验目标相对平面4m/3m（5m）处(-614.518005,-4248.66992,38.955986) ADT source38.956/area363、无洞无液层，最近地面38.8326683，Detour complete path 1 polygon / 2 points；仅有界局部证据，不代表角色移动授权、邻图连通或生产寻路。

独立 Python `verify_modern_navigation.py` 校验 exact source/VMAP/MTR2、native header、候选投影和路径。原 static-only 模式仍 nav_status=unavailable；前三原生图块回归、完整 pilot 4469 instances 与 5442 polys/5078 ground 路径通过。错误目标、已有目录覆盖、非 modern 模式缺旧 maps、NaN/跨目录等拒绝；原始资产全部不变。初始化 Config 默认布尔值消除缺省 debugOutput 时未定义行为，隔离 YAML 显式 debugOutput=false。Native Release、CASC2/2、Python58/58、入口候选1/1、style 通过。实验性完整局部几何候选从5/8增加到6/8；仍无正式客户端登录验证。

复验（从项目根目录）：

```powershell
python -B tools/forever-casc/verify_modern_navigation.py
```
