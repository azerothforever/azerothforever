# 开发文档

- [AzerothForever 现代客户端服务端开发文档](DEVELOPMENT.md)：目标、架构、数据与协议迁移、阶段验收、质量规则和当前进度。

- [P0 CASC 验证记录](verification/P0-CASC.md)：真实 71619 WDC5 文件头验证，构建/复验命令及负向测试。

- [P1-A WDC5 数据解析详细规格](P1-WDC5.md)：固定宽表结构、数据边界与验收。

- [P1-A/B WDC5 验证记录](verification/P1-WDC5.md)：真实 Map.db2 可读记录与地图引用证据。

- [P1-M 地图地形规格](P1-MAP.md)：WDT/ADT 文件引用、地形块及验证。

- [P1-M 实际地形验证记录](verification/P1-MAP.md)：真实 ADT 37,120 高度点和出生点采样。

- [P1-C 区域、种族职业与液体数据规格](P1-CATALOGS.md)：真实 schema 证据、内联 ID、数据关联。

- [P1-C 目录数据验证记录](verification/P1-CATALOGS.md)：真实区域、种族、职业和液体目录表。

- [P1-M2 液体、洞穴与 maps 产物规格](P1-LIQUID.md)：真实区段结构及安全输出标准。

- [P1-M2 液体、洞穴和 MAPS 产物验证](verification/P1-LIQUID-MAPS.md)：真实液体层解析与格式读回。

- [P1-V 模型与碰撞几何规格](P1-VMAP.md)：现代 ADT 实例、M2/WMO 样本和 VMAP 接入门槛。

- [P1-V 真实碰撞样本验证](verification/P1-VMAP.md)：模型放置、M2 和 WMO group 几何证据。

- [P1-V3 原生 VMAP assembler 规格](P1-NATIVE-VMAP.md)：工具独立构建、单实例验证与迁移边界。

项目直接在 `main` 分支开发。每次功能开发前先编写或更新对应开发文档，再按文档实施与验证。

- [P1-V4 单 tile 全量 M2 碰撞导出](P1-M2-TILE.md)：实例去重、真实模型覆盖与原生装配验证。

- [P1-V3 原生 VMAP 单实例实测](verification/P1-NATIVE-VMAP.md)：真实 MDDF 实例经原生装配后的三类产物。

- [P1-V4 单 tile 全量 M2 实测](verification/P1-M2-TILE.md)：785 真实实例覆盖及原生装配。

- [P1-V5 WMO 完整结构清点](P1-WMO-INVENTORY.md)：多 group、碰撞分类、液体、内嵌模型的实测边界。

- [P1-V5 WMO 完整清点实测](verification/P1-WMO-INVENTORY.md)：327 个基础组、现代材质和 BSP 实测。

- [P1-V6 单 group WMO 原生装配](P1-WMO-RAW.md)：真实 BSP 几何、MODF 变换与旧 VMAP048 验收。

- [P1-V6 单 group WMO 实测](verification/P1-WMO-RAW.md)：实际 1,556 三角形原生装配及逐项核验。

- [P1-V7A WMO 液体](P1-WMO-LIQUID.md)：实际 MLIQ 高度、tile flags 与原生装配。

- [P1-V7A WMO 液体实测](verification/P1-WMO-LIQUID.md)：真实 20 高度、12 格液体 flags 原生读回。

- [P1-V7B 内嵌 M2 清点](P1-WMO-DOODADS.md)：MODI/MODD/MODS/MODR 与真实 DoodadSet 交集。

- [P1-V7B WMO 内嵌 M2 清点实测](verification/P1-WMO-DOODADS.md)：6,430 选中实例、328 种模型及碰撞分类。

- [P1-V7C 内嵌 M2 原生变换](P1-WMO-EMBEDDED-TRANSFORM.md)：复用 G3D、真实父子变换与装配验证。

- [P1-V7C 内嵌 M2 实测](verification/P1-WMO-EMBEDDED-TRANSFORM.md)：原生 G3D 转换与 2 个实际内嵌实例装配。

- [P1-V7D 父子联合原生装配](P1-WMO-COMBINED.md)：真实 WMO 与嵌入 M2 作为混合 VMAP 数据。

- [P1-V7D 父子联合原生实测](verification/P1-WMO-COMBINED.md)：3 个真实关联实例混合 VMAP 装配与模型核验。

- [P1-V7E 多 group WMO 规格](P1-WMO-MULTIGROUP.md)：真实多组 root、内嵌实例与原生装配验收。

- [P1-V7E 多 group 实测](verification/P1-WMO-MULTIGROUP.md)：10 个 WMO group、65 个混合实例原生装配与读回。

- [P1-V7F1 现代干燥多组 WMO](P1-WMO-MODERN-DRY.md)：实际 MODD flags、MPY2 与多组嵌入碰撞。

- [P1-V7F1 现代干燥 WMO 实测](verification/P1-WMO-MODERN-DRY.md)：两根、24 组、156 碰撞子实例原生装配。

- [P1-V7F2 大型复杂 WMO](P1-WMO-COMPLEX.md)：实际 split/skip 结构、液体材料与最终根装配验收。

- [P1-V7F2A 复杂 WMO 结构实测](verification/P1-WMO-COMPLEX-INVENTORY.md)：真实 split、skip、非视觉液体与嵌入旗标数据。

- [P1-V7F2B 复杂 WMO 原生实测](verification/P1-WMO-COMPLEX-ASSEMBLY.md)：273 group、3786 实例、双 MLIQ 与原生逐项验证。

- [P1-V8 完整图块合并](P1-COMPLETE-VMAP-TILE.md)：实际顶层与嵌入 model、唯一实例登记及原生装配验收。

- [P1-V8 完整图块原生装配实测](verification/P1-COMPLETE-VMAP-TILE.md)：4,469 碰撞实例统一登记、230 模型及 311 WMO 组验证。

- [P1-V9A 核心运行时读取与查询](P1-NATIVE-RUNTIME.md)：直接使用 GridTerrainData、原生 VMAP 和实际射线。

- [P5-D4c 实体地形射线证据](P5-ENTITY-TERRAIN-EVIDENCE.md)：675 组静态/地形交叉统计，24 组明确穿越。

- [P5-D5 实体候选 scope](P5-ENTITY-CANDIDATE-SCOPE.md)：完整起点、实体、图块与显示及射线证据绑定。

- [P5-D5b 实际实体证据适配器](P5-ENTITY-CANDIDATE-ADAPTER.md)：675 组真实局部验证与 C++ 逐条一致。

- [P5-D6a 现代 Creature 显示来源](P5-MODERN-CREATURE-DISPLAY-SOURCE.md)：180 可读记录和 86 旧候选模板零重合，明确数据边界。

- [P5-D6b 现代 GameObjects 位置来源](P5-MODERN-GAMEOBJECT-SOURCE.md)：1526 完整关系，2 处旧 GO 坐标近邻且显示 ID 一致。

- [P5-D6c 现代对象局部几何](P5-MODERN-GAMEOBJECT-GEOMETRY.md)：6 条现代对象实际地表，4 组原始与旧坐标射线分类一致。

- [P5-C2a 局部移动证据](P5-LOCAL-MOVEMENT-EVIDENCE.md)：绑定最新观察、独立几何证据及离线位置推进。

- [P5-C2b 实际有限导航路径](P5-LOCAL-NAVIGATION-PATH.md)：3/3 实际 5m 地表完整 Detour 路径与地形、静态证据。

- [P5-C2c 实际移动候选证据输入](P5-LOCAL-MOVEMENT-FIXTURE.md)：3/3 实际 C++ 实验位置推进，9/9 错证据拒绝。

- [P5-C2d 地表移动覆盖](P5-LOCAL-MOVEMENT-SURFACE-COVERAGE.md)：7/7 真实地表出生候选 C++ 实验推进。

- [P5-C2e 地下候选移动](P5-LOCAL-MOVEMENT-UNDERGROUND.md)：唯一经过验证的地下 WMO 支撑约束。

- [P6-A 技能数据目录](P6-SPELL-CATALOG.md)：实际 71619 法术名称 ID/效果关系与未知边界。

- [P6-B 物品目录](P6-ITEM-CATALOG.md)：实际现代物品、效果与关系验证，后续变长 ItemSparse。
