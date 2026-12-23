# P1-V7F2B：最后大型现代 WMO 完整隔离原生装配

本地 71619 zhCN Map 0 tile (32,48)，WMO root 7962574 / RootWMOID 21138 / MODF ID 10047。按上一阶段真实证据，289 个基础组实际读取，16 个不可达/antiportal flags 过滤，273 个有效组及 864,177 个原始顶点、955,905 个唯一 BSP 三角形输出。split index280 的原 group ID 0 按实际父 index279 继承 85904，并经独立 raw/native verifier 核验。

6069 实际选中 MODD，307 种 M2 核验，3,785 个有碰撞内嵌实例、2,284 个零碰撞实例，合计 178 种碰撞 M2，9,602 个不同 M2 模型三角形。实际 parent 单位比例、MODD flag mask 0x30 使用固定参考核心的原始碰撞选取机制作限定样本验证，0x10/0x20 的游戏语义本身尚未确认。生成 3,786 实例、179 种模型（178 M2 + 1 WMO）。两组非视觉液体原生比较通过：

| group FileDataID | LiquidType | tile grid | height samples | wet tiles | 局部 min/max |
|---:|---:|---|---:|---:|---|
| 7964807 | 13 | 5×5 | 36 | 25 | -7.636057 / -7.636057 |
| 7964878 | 1344 | 97×142 | 14014 | 2677 | -6.482955 / 0 |

原生及独立 Release 编译成功、CTest 各 2/2，新增 skip、split 继承、坏父索引拒绝。原生 assembler 退出 0，独立 `native_validated=true`：273 group 的原始 vertices/triangle indices、继承 ID、双液体量/高度/flags、BIH 对象数量、全部原生实例与模型集合均逐项比对。

## 复现

创建两个新的空目录 `build-forever-casc/verification/wmo-complex`、`wmo-complex-vmaps`，后者同属 verification。

```powershell
& .\build-forever-native\bin\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-complex-output build-forever-casc/verification/wmo-complex
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/wmo-complex build-forever-casc/verification/wmo-complex-vmaps
python -B tools/forever-casc/verify_vmap_mixed.py build-forever-casc/verification/wmo-complex `
  build-forever-casc/verification/wmo-complex-vmaps
```

探针退出 3 仍源于独立 Map.db2 部分加密数据；样本输出成功。实际 raw WMO `FILE00797FCE.xxx` 16,196,405 B、dir_bin 265,044 B，native `.vmtree` 77,821 B、`.vmtile` 325,608 B、`FILE00797FCE.xxx.vmo` 39,461,119 B。179 `.vmo`、1 tile、1 tree 均在隔离目录。

本阶段已验证测试 tile 的 **8/8 个 WMO root 在隔离样本中完成原生装配**，包括复杂 root、真实液体与全部有碰撞内嵌实例。仍需将 8 root 原始实例和 454 个有碰撞顶层 M2 统一 ID、模型去重并在同一个 tile 原生装配；跨 tile registry、实际 GridTerrainData/VMAP runtime queries、寻路及整个登录协议尚未验收。禁止合并中间的隔离 synthetic ID 造成冲突。所有游戏派生文件不提交 Git。
