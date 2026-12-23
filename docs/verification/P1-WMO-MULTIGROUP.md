# P1-V7E：真实多组 WMO 原生装配实测

本地 WoW Forever 1.60.1.71619，Map 0 tile (32,48)，WMO FileDataID 110750、MODF UniqueId 71448、root flags=5。10 个真实 base group（FileDataID 110751–110760，group ID 1512–1520、1522）全部读取，无液体、无 skip flags。真实 WMO 顶点 19,533、BSP 唯一三角形 22,550。87 个选中 MODD 定义全部核验：64 有碰撞、23 零碰撞；23 种不同 M2 中有碰撞模型 16 种，去重模型三角形数 916。

父 WMO 与 64 碰撞子实例通过实际 G3D 变换和隔离 ID 一次原生装配。native / standalone Release 编译及 CTest 均为 2/2，多组 raw fixture 及错误 group count 拒绝测试通过。原 native VMAP 的 51 M2 样本、多干/湿 WMO、内嵌 M2、父子混合样本全部通过多组 verifier 回归。

## 复现与结果

创建两新的空目录 `build-forever-casc/verification/wmo-multigroup`、`wmo-multigroup-vmaps`，后者也在 verification 下。

```powershell
& .\build-forever-native\bin\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-multigroup-output build-forever-casc/verification/wmo-multigroup
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/wmo-multigroup build-forever-casc/verification/wmo-multigroup-vmaps
python -B tools/forever-casc/verify_vmap_mixed.py build-forever-casc/verification/wmo-multigroup `
  build-forever-casc/verification/wmo-multigroup-vmaps
```

探针退出 3（独立 Map.db2 部分加密），WMO 样本导出成功；原生 assembler 退出 0，17 个 `.vmo`（1 WMO+16 M2）、1 `.vmtree`、1 `.vmtile`。实际 raw WMO 370,476 B、dir_bin 4,574 B，原生 `FILE0001B09E.xxx.vmo` 913,832 B、`000.vmtree` 1,269 B、`000_32_48.vmtile` 5,602 B。独立 `native_validated=true`，共 65 个真实实例，所有 10 group 的头、原始顶点、BSP 唯一三角索引、BIH 对象数及 LIQU 状态全部比对，M2 同样精确比对。

截至 P1-V7E 已有 5/8 个 WMO root 的隔离原生装配链路；其它三个 root 有非零 MODD flags、现代 MPY2 或复杂液体/skip groups，仍需要专项实测。全 tile、全图 runtime 及客户端登录均未验收。
