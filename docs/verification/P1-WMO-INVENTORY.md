# P1-V5：北郡谷 WMO 结构清点实测

客户端 1.60.1.71619，地图 0、tile (32,48)，8 个真实 MODF 实例、8 个不同根模型。第一次仅 26/327 组通过；301 个现代组因旧 MOPY 材质记录检查失败。参考用户指定 ForeverCore 固定提交验证 MPY2 四字节材质记录、MOHD flags 与 numLod 的独立 16 位布局，更新解析器并重跑。

## 实测结果

| 根 FileDataID | Base groups | MPY2 groups | 三角形 | 旧材质候选 | 唯一 BSP 引用三角形 |
|---:|---:|---:|---:|---:|---:|
| 107202 | 1 | 0 | 1752 | 1752 | 1752 |
| 108104 | 1 | 0 | 4514 | 1658 | 4514 |
| 108106 | 1 | 0 | 730 | 730 | 730 |
| 108121 | 1 | 0 | 826 | 826 | 826 |
| 110750 | 10 | 0 | 22550 | 5148 | 22550 |
| 111538 | 12 | 0 | 21242 | 5689 | 21242 |
| 7556033 | 12 | 12 | 30119 | 18377 | 30119 |
| 7962574 | 289 | 289 | 968432 | 323179 | 968432 |
| 合计 | 327 | 301 | 1050165 | 357359 | 1050165 |

327/327 base group 完全读取，通过材料、顶点数量、索引和 BSP 引用边界检查。没有零或重复基础组引用；两种现代 root 的 numLod=4，另有 903 个 LOD 槽位未作为 base group 重复统计。

- 957,108 顶点；全部使用 MOVI 的 16 位索引。所有组均有 MOBN，合计 295,213 节点记录，MOBR 3,696,257 引用；去重为 1,050,165 三角形（尚未校验 BSP 节点树连接）。
- 旧材质条件仅命中 357,359 面，不能用于现代碰撞全量导出。必须优先研究 BSP 原始集合，并保留针对特殊 group 的过滤。16 个 group 的 flags 匹配原有不可达/antiportal 规则。
- 3 个 group 有 MLIQ，4 个有非零 groupLiquid 字段（仍需按照 root flags 区分现代/旧液体 ID）；6,731 个 MODR 引用，根声明 doodad 定义与集合须在下一阶段处理。
- 8 个 WMO 中 108106 与 108121 均为单 group、无液体、无内嵌 doodad，可先建立原生 WMO 实际序列化链路。

## 复现及边界

```powershell
& .\build-forever-casc\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-inventory
```

Release 构建成功，CTest 2/2 通过。新增 fixture 涵盖 MOPY、MPY2、双布局歧义、无几何及 BSP 重复引用。实际日志 `wmo_inventory_complete=1`；退出 3 来自独立 Map.db2 加密尾部，WMO 清点本身成功。未生成 WMO raw 或最终 VMAP 文件，未启动世界服，尚不能声称完整图块碰撞。

来源： [Shauren 的 MPY2 支持](https://github.com/TrinityCore/TrinityCore/commit/f22be111ae)，[Karrz1 固定参考文件](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp)。数量全部来自本地 71619 实测，而非复制参考核心的统计。
