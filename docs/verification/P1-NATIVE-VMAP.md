# P1-V3 原生 VMAP 单实例验证

## 环境及输入

- 客户端：WoW Forever zhCN 1.60.1.71619；地图 0、tile (32,48)、obj0 FileDataID 778028。
- M2 FileDataID 7549691，原始碰撞网格 30 顶点、48 三角形，VMAP048 raw 文件 744 字节。
- 实际 MDDF UniqueId 10508，原始比例 1244/1024=1.21484375；dir_bin 70 字节，map=0，tileX=32，tileY=48，flags=1，NameSet=0。
- 编译：VS 18 2026 x64、CMake 4.5.2、Boost 1.81、OpenSSL-Win64；`APPS_BUILD=none`、`TOOLS_BUILD=maps-only`、`BUILD_TESTING=OFF`，独立 `build-forever-native`。无需安装或连接 MySQL；正常 server/dbimport 配置依旧使用 MySQL REQUIRED。
- `cmake --build build-forever-native --config Release --target vmap4_assembler --parallel 4` 成功，工具位于 `bin/Release/`。独立 CASC 工具编译、CTest 2/2 通过。

## 实际装配

从项目根目录运行以下命令（两个目录均仅用于隔离验证）：

```powershell
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/models build-forever-casc/verification/vmaps
```

退出码 0，日志 `Ok, all done`；按真实模型计算 bounds、建立 Map 0 tree、转换模型。实际输出：

| 文件 | 字节 | 验证 |
|---|---:|---|
| `000.vmtree` | 65 | `VMAP_4.8`，tiled，`NODE` |
| `000_32_48.vmtile` | 98 | `VMAP_4.8`，1 个真实实例，ID 10508，flags 5，树引用 0 |
| `FILE007332FB.xxx.vmo` | 1860 | `VMAP_4.8`，`WMOD` |

独立二进制校验确认 tile 坐标、原始实例 ID、比例、位置、旋转及文件名与 dir_bin 一致；原生装配器生成的有效 AABB：

- low=(26060.6543, 17225.4258, 71.8464)
- high=(26089.8398, 17254.5332, 109.5551)

这证明真实 71619 M2 → raw → placement → 当前原生 assembler 最终格式链路成立。**不证明完整 tile、WMO、mmap、世界服运行时加载或客户端可登录。** 所有游戏派生产物保持在 ignored build 目录，未提交。
