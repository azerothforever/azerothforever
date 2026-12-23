# P1-V7C：真实 WMO 内嵌 M2 的原生 G3D 变换与装配

根项目以可选 `FOREVER_CASC_TOOLS=ON`、`APPS_BUILD=none`、`TOOLS_BUILD=maps-only` 配置成功（VS 2026 x64、CMake 4.5.2）。复用现有原生 G3D 与之前已锁定 CascLib 52f2edcf，不安装 MySQL、不启动服务端。新增原生 `forever_casc_probe.exe` 已构建（`build-forever-native/bin/Release/`）；native CTest 2/2、独立 CASC CTest 2/2 均通过。

## 实际源及原生实例

本地 71619，地图 0 tile (32,48)，WMO root 107202、MODF parent UniqueId 10228、DoodadSet 0。实际两条 MODD index 0/1 均有碰撞，引用同一个模型 FileDataID 199823（8 顶点、12 三角形）。实际父单位比例、子原始 float 比例 1.16，直接复用本项目 G3D 加法/矩阵及 quaternion→Euler，不自创转换公式。

| MODD index | 隔离 ID | 变换后内部坐标 x,y,z | Euler x,y,z（度） | scale |
|---:|---:|---|---|---:|
| 0 | 2147483648 | 25934.28125,17283.39258,81.78175 | 0.0000025,159.500015,-0.0000025 | 1.16 |
| 1 | 2147483649 | 25923.24023,17278.48438,81.78175 | -0.0000025,-20.499985,0.0000025 | 1.16 |

两个 ID 均与本 tile 所有真实 MDDF/MODF 唯一 ID 不冲突；只用于隔离的单 parent 样本，非全图 ID 方案。Raw `FILE00030C8F.xxx` 264 字节，dir_bin 140 字节。真实 parent 与其它 6,428 个内嵌候选实例未导出。

## 复现

```powershell
cmake -S . -B build-forever-native -DFOREVER_CASC_TOOLS=ON `
  -DFETCHCONTENT_SOURCE_DIR_CASCLIB=C:/code/azerothforever/build-forever-casc/_deps/casclib-src
cmake --build build-forever-native --config Release --target forever_casc_probe forever_terrain_test forever_wdc5_test
ctest --test-dir build-forever-native -C Release --output-on-failure
```

在 map-only、Boost/OpenSSL 已配置的构建目录上执行；创建两个新的隔离目录 `wmo-embedded` 和 `wmo-embedded-vmaps`（均在 `build-forever-casc/verification`）。

```powershell
& .\build-forever-native\bin\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-embedded-output build-forever-casc/verification/wmo-embedded
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/wmo-embedded build-forever-casc/verification/wmo-embedded-vmaps
python -B tools/forever-casc/verify_vmap_tile.py build-forever-casc/verification/wmo-embedded `
  --native build-forever-casc/verification/wmo-embedded-vmaps
```

探针退出 3（独立 Map.db2 加密尾部），原生 assembler 退出 0。`000.vmtree` 69 字节、`000_32_48.vmtile` 184 字节、`FILE00030C8F.xxx.vmo` 600 字节。独立校验 2 个实例/1 模型/12 三角形、native_validated=true，实例变换及 AABB 读回通过。真实内嵌 M2 路径成立；尚未合并父 WMO、全地图 registry 或实际游戏服查询。游戏派生产物不提交 Git。
