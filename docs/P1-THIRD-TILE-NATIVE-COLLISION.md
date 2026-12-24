# P1-C8 第三个图块原生 VMAP/MMAP 与真实候选点验证

## 目标

P1-C7 第三图块 Map0(31,43) raw 985 instances、129 models、36601 triangles；源 WDT775971/root ADT777802，已验证 MAPS 0004331.map 133192 bytes。将完全相同 raw 和 MAPS 组装为隔离单 tile native VMAP/MMAP，检查真实开局点而不是任意坐标。仅候选证据，不加载到正式 worldserver，不宣称入场权限或完整图。

## 流程和边界

1. 读取 start-collision-0-31-43-raw 的独立 source/registry/geometry 验证（--third-tile），dir_bin SHA256 7299e9d6c4098c81fcb016b2e06de1b42b08aede8a8a83c04cdf8d6cda68c081、registry f18623b00d1991f5097b9ea162e2ba33109f59fdbf8ff723bdb7fd41a3d93c2e。MAPS batch manifest exact hash df8338776a14e319bada7e94b1c2ecb9d8edadc4fe75a9073d649abce1597d12、source root/tile/build/status 核对。只复制这个 MAPS，source 64MiB/output128MiB，至少1GiB reserve。
2. 在新 ignored start-collision-0-31-43-native 建 maps/vmaps/mmaps 三个空目录，原 vmap4_assembler.exe 输入 exact raw 输出 vmaps；独立 verify_vmap_mixed.verify 确认 985 transforms、129 .vmo mesh、000.vmtree、000_31_43.vmtile（131 files）。基于单图块调用 mmaps_generator.exe 0 --tile 31,43 --threads 2 --silent，从隔离根运行；记录 000.mmap 与0004331.mmtile、大小 hash、log。不改 pilot/第二图块及游戏源。
3. Runtime CheckEntryPoint 固定第三 mode --entry-point-0-31-43，MAPS 0004331.map、native grid43,31、985 instances、map0。可用简单 fixed mode spec 避免重复；保持前两 mode。实际旧 location 由 verify_start_candidates 的 source/native 匹配候选发现，禁止随机/猜测。按同样 10m 静态射线、竖直 LoS、Detour ground nearest 距离报告，失败或无邻近 ground 如实记录，保持 not_entry_authorization=true。
4. 扩充 verify_entry_collision.py 第三模式，独立 source closure 和 raw/native transforms 验证、exact hash MAPS/VMAP tree/tile/MMAP，严格拒绝越界、NaN、错误 data root。原两点 source/native 回归、pilot 全部回归、CASC C++/Python、入口候选测试、style。
5. 仅跟踪真实输出 aggregate/哈希与源证据。不存在的几何、缺失定义和其他图块仍明确不可用，不伪造、不重新定位角色、不修改 auth/client/DB。所有真实数据、模型、导出物保持 ignored，仅提交程序和中文文档。

## 验收

第三图块 native tree/tile 模型完全匹配 raw，MMAP 单 tile 正常生成并原生加载，确切 source 候选点报告，保持旧模式与身份边界。原始文件未改变，生成产物不提交。

## P1-C8 实测结果

第三 native VMAP 131 files（129 模型+tree/tile）、1580955 bytes，985 实例与全部原 raw transforms、model geometry、tree references 独立核对成功。MMAP generator 仅发现一个 map / tile，生成成功；源 raw/MAPS 不变。

| 文件 | bytes | SHA256 |
|---|---:|---|
| 000.vmtree | 20321 | 7b020c28d3669f1edc71cfaea66cea9fb289b89cca74c87b6307f8dde5fdb90b |
| 000_31_43.vmtile | 84722 | 9c2162b476be9f19e0cdb2b27bf2630fe2a14604d2f4378ab0ed41fa09967c41 |
| 000.mmap | 28 | 821ce386e91b6a2e4111337f77ec1e70c585caf3f6cf5a869cbc2d30ece799b4 |
| 0004331.mmtile | 923476 | 5cd672fe8bdf92f840458d28083a89b96777bb0f02b258df5acd47d2ebfa2397 |

真实候选 source 附 3 条记录，对应 2 个不同 XYZ（其中 race3 与 race7 使用同一坐标、不同 orientation / class pairs）：

| 坐标（legacy XYZ） | area / native terrain | static ray / vertical LoS | ground nearest / distance |
|---|---|---|---|
| -6240.319824,331.032989,382.757996 | 132 / 382.75824 | no hit / clear | -6240.31982,331.03299,383.24649 / 0.488494873 |
| -6240,331,383 | 132 / 382.783234 | no hit / clear | -6240,331,383.252716 / 0.252716064 |

完整三模式 source/native report：8 条候选记录中 5 条具有同等局部几何证据，另外 3 条仍 unavailable；不代表入场权限。原完整 pilot 4469 instances，5442 polygons / 5078 ground / 2 polygon path 回归通过。越界、NaN 和错误图块资产拒绝。Release 编译成功、CASC2/2、Python44/44、入口1/1、style 全部通过。

复验：

```powershell
python -B tools/forever-casc/verify_entry_collision.py --second-tile --third-tile
```
