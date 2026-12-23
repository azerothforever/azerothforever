# P1-V6：真实无液体单 group WMO 原生装配

本地 71619 zhCN 客户端，地图 0、tile (32,48)。Release CASC 工具构建成功，CTest 2/2 通过；fixture 验证 MODF flags、16 位 NameSet、scale、重复 BSP 三角形和非法节点范围。

| FileDataID | UniqueId | RootWMOID | GroupWMOID | flags | 顶点 | BSP 唯一三角形 |
|---:|---:|---:|---:|---:|---:|---:|
| 108106 | 12750 | 64 | 46 | 9 | 867 | 730 |
| 108121 | 10463 | 67 | 781 | 9 | 1252 | 826 |

MODF 真实 flags=12，NameSet=0，scale=1024（1.0），DoodadSet=0，dir_bin 2 条 188 字节。读取原始 transform、bounds 并按现有坐标规范写入，没有生成替代碰撞网格。MOBN 子索引、face range 和 MOBR 引用通过检查；输出 BSP 唯一三角形与上一清点一致。

## 复现

创建两个新的 verification 子目录 `wmo-single`、`wmo-single-vmaps`，均位于 `build-forever-casc/verification` 内。

```powershell
& .\build-forever-casc\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-output build-forever-casc/verification/wmo-single
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/wmo-single build-forever-casc/verification/wmo-single-vmaps
python -B tools/forever-casc/verify_vmap_wmo.py build-forever-casc/verification/wmo-single `
  --native build-forever-casc/verification/wmo-single-vmaps
```

探针 `wmo_sample_exported=true`，2 root/2 实例，其余 6 个 WMO 明确未导出；退出 3 源于独立 Map.db2 加密尾部。原生 assembler 退出 0，输出：

| 文件 | 字节 |
|---|---:|
| 000.vmtree | 69 |
| 000_32_48.vmtile | 184 |
| FILE0001A64A.xxx.vmo | 32860 |
| FILE0001A659.xxx.vmo | 39136 |

独立 Python 验证 `native_validated=true`：原生 tile 中所有实例 flags、UniqueId、NameSet、坐标、旋转、比例及 bounds 与 raw dir_bin 相等；原生 VMO root/group ID、group bounds、flags、全部顶点及 1,556 个三角形索引与 raw 完全相等。已确立真实 WMO → raw → 原生 VMAP 文件链路。尚未进行游戏服实际查询、完整碰撞、内嵌 doodad、MLIQ 或地图运行验收，不能声称完整 WMO 适配。

机制来源： [Karrz1 的 BSP 三角选择](https://github.com/Karrz1/ForeverCore/commit/ff699fb5cf)、[Shauren 的 MODF ID 保留](https://github.com/TrinityCore/TrinityCore/commit/382e76f02d)。本地实际计数和输出由上述命令取得，不提交游戏数据。
