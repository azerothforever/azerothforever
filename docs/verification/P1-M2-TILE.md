# P1-V4：71619 单 tile 全量 M2 验证

## 实测输入

- Map 0 Azeroth，tile (32,48)，obj0=778028、obj1=778029。
- 客户端为本地 zhCN 1.60.1.71619；Map.db2 75/81 可读取，6 条加密记录仍未读取。无网络回退、无客户端修改。
- `forever_casc_probe.exe`、`forever_terrain_test.exe` Release 编译成功，CTest 2/2 通过，包含重复实例与冲突 UniqueId 的测试。

## 覆盖结果

| 指标 | 真实结果 |
|---|---:|
| 原始 M2 实例 | 785 |
| 不同 M2 FileDataID | 76 |
| 重复实例 | 0 |
| 有碰撞模型 | 51 |
| 有碰撞实例 | 454 |
| 已核实零碰撞索引模型 | 25 |
| 无碰撞实例 | 331 |
| 唯一模型三角形合计 | 2,038 |
| 明确未导出的 WMO 实例 | 8 |

454 + 331 + 0 = 785；51 + 25 = 76，所有 M2 模型均已从本地完全读取并校验，无失败或替代数据。raw 模型数 51，dir_bin 454 条（31,780 字节）。Map.db2 部分可读导致探针退出 3，这是独立已知状态，并不代表 M2 导出失败。

## 原生装配及独立读回

创建两个空目录 `build-forever-casc/verification/m2-tile` 和 `m2-tile-vmaps`（后者同属 verification）。从项目根目录执行：

```powershell
& .\build-forever-casc\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --m2-tile-output build-forever-casc/verification/m2-tile
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/m2-tile build-forever-casc/verification/m2-tile-vmaps
python -B tools/forever-casc/verify_vmap_tile.py build-forever-casc/verification/m2-tile `
  --native build-forever-casc/verification/m2-tile-vmaps
```

原生 assembler 退出 0，日志 `Ok, all done`；生成 51 个 `.vmo`、`000.vmtree`（9,149 字节）与 `000_32_48.vmtile`（39,056 字节）。独立校验所有 454 个实例的 ID、坐标、旋转、比例和模型文件引用一致；验证有效 AABB 与唯一的树索引、53 个最终文件的格式头。`native_validated=true`。

此结果仅为完整 M2 碰撞子集；仍未覆盖 WMO、WMO 内嵌模型、mmap、完整地图或服务端运行实际查询。全部游戏派生产物保留在 Git 忽略目录中。
