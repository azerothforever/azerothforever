# P1-V9A 原生运行时实测记录

目标客户端：wowf zhCN 1.60.1.71619，Map 0 tile (32,48)，核心 grid (48,32)。使用实际生成的 MAPS v9 与完整 VMAP 4.8；不是完整世界地图。

## 复现

```powershell
cmake --build build-forever-native --config Release --target forever_runtime_probe --parallel 4
& .\build-forever-native\bin\Release\forever_runtime_probe.exe build-forever-casc/verification/maps/0004832.map build-forever-casc/verification/mixed-tile-0-32-48-vmaps
ctest --test-dir build-forever-native -C Release --output-on-failure
ctest --test-dir build-forever-casc -C Release --output-on-failure
```

## 原生查询结果

```text
terrain_loaded=true spawn_height=83.530838 spawn_area=9 hole_height=-100000 wet_terrain=142.366028 wet_area=12 water_height=143.960159
vmap_loaded=true native_grid=48,32 instances=4469 wmos=8
native_model_query_id=2147487433 name=FILE00030C8F.xxx world_x=-8867.71875 world_y=-216.689453 model_height=82.9499664 tree_height=82.9499664 hit_z=82.9499664 hit=1 los=0
native_wmo_liquid_id=10047 group=84813 liquid_type=13 local_height=-7.63605738 world_x=-8755.7832 world_y=1119.73438 world_height=94.3209534
native_runtime_verified=true
```

- 实际地形读取、洞、湿地水面均通过；单独的数据库依赖液体状态方法未改变，原函数体逐字比对一致。
- 真实 M2 来自父实例 10228 的 MODD index 0，原生实例射线、VMAP 树高度和 hit position 相符，视线被遮挡。
- 原生 WMO group 84813 的液面在父模型覆盖范围内变换正确。此 group 采样坐标不在测试 tile 内，验证的是已加载大型模型组的局部液体查询，而非 worldserver 的地面/区域/水状态选择。
- 原生和独立 CTest 各 2/2，通过针对三份核心源码的既有 C++ 规范检查。
- 全量世界、MMAP、现代 DBC/DB2 运行时存储、MySQL、worldserver 客户端登录仍待验收。
