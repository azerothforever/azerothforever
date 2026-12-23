# P1-V8：完整真实测试图块 VMAP 原生合并实测

本地目标 71619 zhCN，Map 0 tile (32,48)。重用 P1-V4 / P1-V7 各阶段已验证实际 raw 源；8 父 WMO 原始 ID 及 454 顶层 M2 ID 均无冲突，4007 个内嵌 `(parent ID, MODD index)` 均唯一。对嵌入项重新在本 tile 分配高位 ID，避免原各隔离目录的 synthetic ID 冲突；按原始文件名和实际数据逐字节核对重复模型，全部一致。未改变实例位置、角度、比例及父 bounds。两个 registry/模型冲突单元测试通过。

## 实际输出

| 指标 | 实测 |
|---|---:|
| 实例总数 | 4,469 |
| 父 WMO / 顶层 M2 / 内嵌 M2 | 8 / 454 / 4,007 |
| 去重模型总数 | 230（8 WMO / 222 M2） |
| WMO 有效 group | 311 |
| 唯一 WMO BSP 面 | 1,037,638 |
| 唯一 M2 模型三角形 | 11,468 |
| 原始 dir_bin | 313,022 B |
| 实际回溯 registry.json | 359,391 B |
| 原始产物总大小 | 18,466,306 B |
| 原生产物总大小 | 43,793,826 B |
| 原生 000.vmtree / 000_32_48.vmtile | 93,009 B / 384,346 B |

原生 assembler 退出 0，230 个 `.vmo`、1 `.vmtree`、1 `.vmtile` 出现在同一输出目录。独立 mixed verifier `native_validated=true`：所有 4,469 实例、所有模型的逐组顶点、BSP 面、flags、native BIH 对象数与 tree 引用、三份实际液体逐字节/逐字段比较通过。三份原生 WMO liquid 数据 `root/group/type/height_count/wet_tiles`: 63/45/13/20/10、21138/84813/13/36/25、21138/85904/1344/14014/2677；最后一个含上一阶段的 group ID 继承。4,007 个 registry 分配 ID 与实际父/子类型、native placement 均一致。

## 复现

从项目根目录运行（输出均必须是新目录）：

```powershell
python -B tools/forever-casc/test_merge_vmap_tile.py
python -B tools/forever-casc/merge_vmap_tile.py mixed-tile-0-32-48
New-Item -ItemType Directory build-forever-casc/verification/mixed-tile-0-32-48-vmaps
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/mixed-tile-0-32-48 build-forever-casc/verification/mixed-tile-0-32-48-vmaps
python -B tools/forever-casc/verify_vmap_mixed.py `
  build-forever-casc/verification/mixed-tile-0-32-48 build-forever-casc/verification/mixed-tile-0-32-48-vmaps
```

已获得完整测试 tile 的已核验顶层及内嵌静态碰撞模型联合原生格式；不是全地图转换，tile 本地 ID registry 尚不能用于相邻 tile 或实际服务器部署。下一步用核心 native API 实际读取该 tile，验证高度/LoS/碰撞/液体等查询及 GridTerrainData；所有实验文件与 registry 均未提交 Git，不修改客户端文件。
