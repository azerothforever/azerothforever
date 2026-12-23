# P1-V9A：实际核心地图 / VMAP 运行时查询

## 目标和范围

P1-V8 的完整测试图块已有原生 MAPS v9 / VMAP 4.8 文件及 4,469 实例独立校验。现在采用当前核心真实 `GridTerrainData` 和 `StaticMapTree`、`ModelInstance`、`GroupModel` API 验证文件实际可加载和实际几何查询，不通过自行模拟核心算法证明自己正确。使用 `FOREVER_CASC_TOOLS=ON` 的原生可选 native probe，`APPS_BUILD=none`，不启动服务器、不需要 MySQL、不伪造数据库/DBC。

## 结构及依赖

- `GridTerrainData.cpp` 的最后 `GetLiquidData` 依赖全局 `sLiquidTypeStore`、`sAreaTableStore`，其余实际 MAP 文件读取、高度、area、hole、液体高度不依赖全局 DBC。将这一方法原封不动移到同目录 `GridTerrainLiquidData.cpp`，正常 game CMake 仍收集两个翻译单元，函数签名/逻辑不变。native runtime probe 只链接原始 `GridTerrainData.cpp` 与项目 common，不构建伪造 DBC；因此只检验真实读取、地形高度、孔洞、原始水面高度，不宣称 DBC 依赖的游戏水状态已驗证。
- native 选项下新增 `forever_runtime_probe`（链接现有 `common`、G3D），不改变默认构建、正式数据文件或服务器配置。用真实 `0004832.map`，VMAP 目录 `mixed-tile-0-32-48-vmaps`。`GridTerrainLoader` 用 world grid (48,32)，`StaticMapTree::getTileFileName(map,48,32)` 生成 `000_32_48.vmtile`，这是核心既有命名约定。
- Native `VMapMgr2::existsMap` 与 `StaticMapTree::InitMap / LoadMapTile(48,32)` 必须成功；`GetModelInstances` 数量 4469，每个真实实例均有 WorldModel，8 父 WMO。对 registry 已验证的 107202/child0 ID 2147487433（FileDataID 199823）用实际 M2 的内部 AABB 中心附近垂直射线验证 `ModelInstance::intersectRay` 与 `StaticMapTree::getHeight / GetObjectHitPos / isInLineOfSight`，在模型实际命中点的小范围内验证高度与 hit 互相一致，视线真实阻挡。不依赖挑选随机坐标；若真实样本不命中则拒绝并记录原因。坐标输出原世界坐标（既有 VMapMgr2 转换为逆函数）。
- 额外利用实际父 WMO ID 10047 的原生 WorldModel，取真实有液体的 group 84813（5×5、type13、全部高度 -7.636057），以真实启用 tile 的内部角落采样原生 `GroupModel::GetLiquidLevel`。如能通过真实 `ModelInstance::GetLiquidLevel` 转换父实例水面高度则记录；不将单独 group 的液体查询夸称完整游戏水状态。

## 接受标准

1. 真正编译 `GridTerrainData.cpp`（非复制或重写），native probe 链接 `common` 和 G3D；native/standalone 单元测试通过。正常 server 的 DBC 相关函数迁移保持 exact 方法正文，full server build 尚未验证。
2. 实际 MAP m0 tile (32,48) `Load` 成功：world(-8949.95,-132.493) height 83.5309±0.02、area9；hole(-8659.37495,-117.70833) 返回 INVALID_HEIGHT；真实湿格 (world -8534.37495,-459.375) 地形 142.366±0.02、水面 143.96016±0.02、area12。独立先前 raw map 实际采样为期望。
3. 核心加载 4469 个世界物件、8 个 WMO；实际模型射线核心高度/碰撞点一致（0.05 容差），LoS 被阻挡，真实液体 group 84813/type13 水高 -7.636057±0.001。明确 native world 坐标及运行时输出。
4. 输出真实日志至 ignored verification，更新 `docs/verification` / DEVELOPMENT，提交双语规范后正常推送。下一阶段实际 mmap generator 或查询、地图数据全量提取与 P2，不宣称全部地图或现代客户端已可登录。
