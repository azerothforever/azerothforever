# P1-V7A：真实 MLIQ WMO 原生装配

本地 1.60.1.71619 zhCN，地图 0 tile (32,48)，WMO FileDataID 108104（RootWMOID 63、GroupWMOID 45、group flags=4105、MODF UniqueId 10544、flags=12、NameSet=0、scale=1024、DoodadSet=0）。Release 编译成功、CTest 2/2 通过，干 WMO 以前的原生结果也通过新 verifier 回归。

真实 groupLiquid=5，root flags=5，通过现有 LiquidType 兼容规则解析为 ID 13，在实际 WDC5 LiquidType 中验证存在、MaterialId=1、SoundBank=0。MLIQ 自身材质字段为 10（不同于 DB2 MaterialId），实际 3×4 格、4×5 顶点网格，20 个高度，10 格有效液体、2 格 disabled，局部高度 0..1.46337890625。4,183 个顶点、4,514 个唯一 BSP 三角形与 P1-V5 计数一致。

## 复现

先创建两个新的空目录 `build-forever-casc/verification/wmo-liquid`、`wmo-liquid-vmaps`，后者同属 verification。

```powershell
& .\build-forever-casc\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-liquid-output build-forever-casc/verification/wmo-liquid
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/wmo-liquid build-forever-casc/verification/wmo-liquid-vmaps
python -B tools/forever-casc/verify_vmap_wmo.py build-forever-casc/verification/wmo-liquid `
  --native build-forever-casc/verification/wmo-liquid-vmaps
```

探针明确只输出 1 WMO，退出 3 源于 Map.db2 独立加密尾部；原生 assembler 退出 0，输出：`000.vmtree` 65 字节、`000_32_48.vmtile` 98 字节、`FILE0001A648.xxx.vmo` 186,364 字节。独立校验 `native_validated=true`，原生模型所有顶点、三角索引、LIQU 维度、corner、type、20 个高度及 12 格 flags 与 raw 一致；通过 MBIH 的原生结构读取 LIQU，不靠搜索 magic 标签取巧。

截至本阶段已实测装配 3/8 WMO root，含 6,070 个 BSP 三角形，另 5 root 仍须处理内嵌 M2、多 group、复杂液体。未执行世界服启动、游戏查询或地图全量装配。
