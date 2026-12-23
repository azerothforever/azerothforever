# P1-V7D：真实 WMO 父子混合装配验证

本地 71619，地图 0 tile (32,48)，WMO 107202 / MODF ID 10228。实测 root flags=0、groupLiquid=15、无 MLIQ，符合旧格式的无液体 sentinel。通过前一步验证的两条内嵌 M2（FileDataID 199823，隔离 ID 2147483648/9）和同一真实父 WMO 一同输出；父 NameSet、bounds、position、rotation 和比例保持原始数据。

- 原生及独立工具 Release 构建/CTest 各 2/2 通过。
- Raw 两种模型（父 WMO 1,752 BSP 三角形、子 M2 12 三角形）和 3 条实际实例记录。parent ID 保留，两个子 ID 为明确隔离样本 ID。
- 父几何仅当已实际转换全部被选中内嵌引用时方允许输出；不将其它 7 WMO 或非验证模型填补进 tile。

## 复现

在 `build-forever-casc/verification` 内先创建两个空目录 `wmo-combined`、`wmo-combined-vmaps`。

```powershell
& .\build-forever-native\bin\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-combined-output build-forever-casc/verification/wmo-combined
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/wmo-combined build-forever-casc/verification/wmo-combined-vmaps
python -B tools/forever-casc/verify_vmap_mixed.py build-forever-casc/verification/wmo-combined `
  build-forever-casc/verification/wmo-combined-vmaps
```

探针退出 3（独立 Map.db2 加密尾部），原生 assembler 退出 0。实际输出：`000.vmtree` 73 B、`000_32_48.vmtile` 270 B、`FILE0001A2C2.xxx.vmo` 83,568 B、`FILE00030C8F.xxx.vmo` 600 B。独立 verifier `native_validated=true`：三条完整原生引用、WMO 原始 bounds、M2 计算 bounds、全部顶点/三角形索引、root/group 信息一致。

新混合 verifier 对此前实际 M2 单 tile（454 实例/51 模型/2,038 唯一模型三角形）、两个干 WMO、一个湿 WMO、两个独立内嵌 M2 都完成额外精确模型读回验证。至此 4/8 个 WMO root 在隔离样本中成功原生装配。尚未原生装配完整 tile、其它复杂多组 WMO、全图 ID registry 或运行时查询。
