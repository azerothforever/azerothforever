# P1-V7F2A：最后复杂 WMO 实际结构核验

本地 71619 zhCN，Map0 tile (32,48)，root 7962574 / MODF ID 10047。CASC Release 构建及 CTest 2/2 通过。以下全部为实际本地文件统计：

- parent MODF flags=12、scale=1024（单位）；289 base group 全部读取。实际 skip 16 组都由 flags 命中，额外 antiportal 名称命中为 0；剩余 273 组共有 864,177 顶点、955,905 个唯一 BSP 三角形。完整 289 组的原始计数为 879,410 顶点、968,432 三角形。
- 实际 split child 1 个：base index 280 原 groupID=0，直接父 base index 279，继承 GroupWMOID 85904。索引合法、非自指且非嵌套；后续实际 raw 应写 85904，不将拆分后的 0 凭空当面积 ID。
- selected MODD=6,069；307 种真实 M2，3,785 碰撞、2,284 零碰撞，均再次完全读取。实际 MODD 高位 flags mask 为 0x30（0x10 与 0x20 的组合，确切游戏语义尚未核实）。所选实例计数与 P1-V7B 相同，复杂 group 名称过滤未进一步减少引用。

## 两个确实存在的 MLIQ

| FileDataID | raw groupLiquid | 解析 LiquidType ID | DB2 MaterialID | Material flags / LVF | tile 维度 | height 数 | wet tiles |
|---:|---:|---:|---:|---|---|---:|---:|
| 7964807 | 5 | 13 | 1 | 1 / 0 | 5×5 | 36 | 25 |
| 7964878 | 1344 | 1344 | 130 | 1 / 0 | 97×142 | 14014 | 2677 |

两种 Material flags 均为 1，未置 VisualOnly (0x2)，0 个视觉液体组。两个实际 MLIQ 的 header/height/flags 边界、维度和坐标高度有限性已验证，不使用替代液体。MaterialID 130 为真实 WDC5 copy，已验证 ordinal flags 读取。两者尚未输出为原生 VMAP；只读核验通过。

```powershell
& .\build-forever-casc\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-complex-inventory
```

`complex_inventory_complete=true`，独立 Map.db2 加密尾部仍退出 3。来源为 [固定 ForeverCore split/skip 逻辑](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/vmapexport.cpp)、[LiquidMaterial 布局](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/extractor_common/ExtractorDB2LoadInfo.h)、[VisualOnly flags](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/common/Collision/Maps/MapDefines.h)。所有数值为实际 71619 数据，而非外部统计。下一阶段 F2B 实际装配、split ID、双液体完整原生读回与 3,785 个子实例；不宣称当前 8/8 已装配。
