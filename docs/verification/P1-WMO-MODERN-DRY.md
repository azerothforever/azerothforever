# P1-V7F1：真实现代多组干燥 WMO 原生装配

本地 71619 zhCN，Map 0 tile (32,48)。原生与独立 CASC Release 编译成功、CTest 各 2/2；已知渲染 flags 0x1/0x2 变换保持一致、未知位拒绝、7556033 实际 0x10 的限定参考实验均有测试。实际 111538/7556033 各 12 组 base geometry 已从客户端完整读取、校验 BSP、原生装配及逐组比较。

| 实测指标 | 111538 | 7556033 |
|---|---:|---:|
| MODF UniqueId | 71446 | 10286 |
| 根 flags | 5 | 1055 |
| 实际 group 数 | 12 | 12 |
| 实际顶点 | 19122 | 30218 |
| 唯一 BSP 三角形 | 21242 | 30119 |
| 所选 MODD 数 | 122 | 150 |
| 真实 flags mask | 0x2 | 0x10 |
| 碰撞子实例 | 76 | 80 |
| 零碰撞实例 | 46 | 70 |
| 原生实例总数 | 77 | 81 |
| 原生模型总数（含父） | 18 | 10 |
| 唯一 M2 模型三角形 | 783 | 299 |

两个 root 均无液体、无 skip flags。111538 现代 set0/set1 并集；实际旗标 0x2。7556033 为 12 个 modern MPY2 group，实际 0x10 最初拒绝，参考固定 ForeverCore `ExtractSet` 按实际选中引用与碰撞 mesh 的选择方式执行限定的 7556033 实验；未建立该 bit 的游戏内语义或 split group 的 WMOAreaTable/runtime 意义。

## 复现

为各 root 建立单独新空目录 `wmo-root-111538` 及 `wmo-root-7556033-retry`，以及对应 `-vmaps` 目录，均位于 `build-forever-casc/verification/`。命令示例：

```powershell
& .\build-forever-native\bin\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-dry-root-output build-forever-casc/verification/wmo-root-111538 111538
& .\build-forever-native\bin\Release\vmap4_assembler.exe `
  build-forever-casc/verification/wmo-root-111538 build-forever-casc/verification/wmo-root-111538-vmaps
python -B tools/forever-casc/verify_vmap_mixed.py build-forever-casc/verification/wmo-root-111538 `
  build-forever-casc/verification/wmo-root-111538-vmaps
```

7556033 使用上述对应路径及最后一个参数 7556033。两次实际探针退出 3 均源于独立 Map.db2 加密尾部，assembler 退出 0，独立 `native_validated=true`。111538 raw WMO 357,848 B、dir_bin 5,414 B，native vmtree 1,593 B/tile 6,634 B/WMO 871,716 B；7556033 raw WMO 544,262 B、dir_bin 5,694 B，native vmtree 1,741 B/tile 6,978 B/WMO 1,277,796 B。原生实例、所有 24 个 group 的完整几何及 BIH 对象数、全部实际有碰撞 M2 网格、flags 与 bounds 已逐项比较通过。

当前 7/8 个 WMO root 获得独立原生装配输出；最后 7962574 的复杂组、拆组 ID、液体和 3,785 个碰撞子实例待下一阶段实测。完整 tile、全局 ID、运行时和客户端登录仍未验收。
