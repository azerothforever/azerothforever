# P5-B3 已核验 pilot 入场点的 VMAP/MMAP 精确几何取证

## 范围与依赖

P5-B2 5/8 实际旧开局点 source ADT/native MAPS 候选一致，但只有 Map0 tile(32,48) 拥有 P1-V9A/B 的已核验完整局部 VMAP 和 native MMAP。此阶段只使用已有 pilot 数据，精确核对该旧开局候选保存 XYZ 的静态碰撞与地面网格，不生成其他图块、不改生产地图或角色授权。

## 验证设计

- 扩展现有 native runtime_probe 独立 --entry-point 模式，参数只含本地已验证数据目录及有限 world XYZ；固定 Map0 tile(32,48)，按 world Y/X -> WDT tileX/Y 换算并拒绝越界。仅加载原生 MAPS/VMAP/MMAP；使用 native Map0 的现有 MapTree 和 Recast/Detour，不重写碰撞或寻路。MAPS 地表非 hole、finite、保存 Z 差 <=1；精确核对 native MAPS area 与此前独立 source/地图值。
- 从保存位置上方 5m 朝下查询 10m 有界静态 VMAP height，使用原生 world->internal 转换。无相交以 no_hit 单独输出，不用伪造地表或判定世界可通行；有命中输出原高度与候选地表/保存高度差。只验证从 Z+0.5 到 Z+2 的局部竖直 line-of-sight，不能代表人物胶囊或动态碰撞。源数据缺失、加载失败、无效命中须拒绝或报告不可核验；不把无命中当成缺失图块已经加载。
- Detour 使用原生 (worldY,Z,worldX) 向量、中等固定 extents (3,5,3)，仅 NAV_GROUND flag，nearest polygon 非零、成功状态，输出原地保存位置、nearest world point 与三维距离；不得移动/修正角色。可复用 P1-V9B 的 <=5m 局部投影候选门槛，不能证明移动或权限。没有匹配 polygon 则明确不可核验。
- Python 只读实际 8 个候选结果，按 exact map/tile 过滤有 P5-B2 几何证据且 pilot 可验证的点；其余点明确缺 VMAP/MMAP 或地形证据，不造文件。核对 pilot MAPS copy 与原文件 SHA256，VMAP tree/tile/model 文件集合逐个对照已验证原目录、限制文件数/尺寸，不跟随链接；MMAP hash 与 P1-V9B 已记录的两文件一致。调用独立 native probe，验证输出 identity/ground projection 和实际 source/native 数据，记录聚合分类与数值。若外部文件/校验和失配则不查询、不假装通过。

## 验收与风险

仅编译已存在 native probe 目标，原 P1-V9A/B runtime regression、CASC CTest/Python 及候选协议专项保持通过。真实 pilot 精确点的 MAPS z/area、VMAP down ray hit/no_hit、有限线段 LoS、Detour ground projection 原样保存证据。其他 7 个点缺完整局部数据需后续受限提取；不能据此证明全地图、单位移动、平台/室内/动态障碍或正式 71619 入场。客户端保持只读，所有生成物仍在忽略目录。

## P5-B3 实测

实际重新核对 8 个源 ADT 候选点，仅 1 个具有已核验 pilot 完整局部数据，7 个缺证据并保留 unavailable。pilot Map0(32,48) 的 MAPS copy 一致，232 个 VMAP 文件逐个比对长度及 SHA256，与 P1-V9B 已记录的两个 MMAP SHA256 同样一致。精确点 native MAPS 高度 83.530838、area9；10m 有界向下静态 VMAP 射线无命中（不伪造高度），局部竖直 LoS clear；原生 Detour ground polygon 存在，nearest world(-8949.9502,-132.492996,83.7788086)，与保存候选三维距离 0.247612m。未移动角色。旧 native runtime 回归仍为 4469 实例/8 WMO、5442 polys/5078 ground、2 polygon/2 point 完整路径；CASC CTest 2/2、Python 30/30、候选入场专项 1/1、C++ codestyle 通过。新版严格输出字段独立解析在同精确点再次验证。没有假定其他七点可碰撞或寻路、未提供正式入场授权。
