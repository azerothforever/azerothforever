# P1-C5 第二真实图块原生碰撞验证结果

目标 71619 zhCN Map1(32,37)，仅本地验证，不接入正式 worldserver。真实 WDT 782779、root ADT 784900，来源与 P1-C4 一致。

| 文件或资产 | 数量/大小 | SHA256 |
|---|---:|---|
| MAPS 0013732.map | 132680 B | e43e9141c8944b1f62d30730bd5b25fcaa2945cc5c48c21f97322eae1da911af |
| VMAP 001.vmtree | 6409 B | 0778604273eee606f760b572f9033df155e78c12e6de52f1f0caebf10118c834 |
| VMAP 001_32_37.vmtile | 27102 B | 9ae07ffcef1ba35cba122e81b436b0eb5d7c65060972a31de1cefe2dbc73abfb |
| VMAP 全部（88 个 .vmo + tree/tile） | 90 / 414543 B | 逐模型独立核对 |
| MMAP 001.mmap | 28 B | de2b803256f8f47a20793cbb5374c1e8fba0c97f0157d40e02a37239e40256ef |
| MMAP 0013732.mmtile | 482044 B | eb70754af78e78923e0eb2a27ee505b7261f0407d40024090ba1f21303d54cfa |

原生 assembler、mmaps_generator 均退出 0；后者只发现 1 map / 1 tile。315 实例的模型、变换、WMO bounds、tree reference 及 9145 独特三角形全部与 raw 核对一致。原 raw 与 MAPS 未改变，全部资产仍位于 ignored verification 目录。

## 真实候选点

- 旧 race6 坐标（-2917.580078125, -257.9800109863281, 52.99679946899414），源 ADT 和 native MAPS 完全通过候选匹配。
- native 高度 52.9968452、area 221；10m 静态下射线无命中，竖直 LoS clear。
- Detour ground 最近点 (-2917.58008, -257.980011, 53.32267)，距离 0.325870514，候选范围内。
- 8 个真实开局位置中 2 个已有完整局部 MAPS/VMAP/MMAP 查询证据，另外 6 个暂缺同等证据。没有创建或入场授权。
- 拒绝越界、NaN、错误图块资产；原 Map0 pilot 高度 83.530838，4469 实例、5442 polygons、5078 ground、2 polygon / 2 point 路径回归通过。

## 复验

```powershell
python -B tools/forever-casc/verify_entry_collision.py --second-tile
ctest --test-dir build-forever-casc -C Release --output-on-failure
python -B -m unittest discover -s tools/forever-casc -p 'test_*.py'
ctest --test-dir build-forever-protocol -C Release -R '^modern_world_entry_candidate$' --output-on-failure
```

Release native probe 编译、真实双点校验、CASC C++ 2/2、Python 42/42、入口候选 1/1、C++ style 通过。此证据不代表完整世界地图或真实客户端登录成功。
