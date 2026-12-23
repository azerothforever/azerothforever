# P1-M 验证记录：71619 WDT/ADT 地形

真实客户端 WoW Forever 1.60.1.71619（wowf，CN），使用 P1-A/B 已解析的真实 Map.db2 记录 0（Azeroth）。

| 检查 | 实际证据 |
|---|---|
| WDT | 775971，MVER 18 |
| MAIN / MAID | 736 个存在 tile，736 个具备 root FileDataID |
| 选定 tile | x=32，y=48（基线出生点坐标推导） |
| root ADT | 778027，477,275 字节，MVER 18 |
| Obj0 / Obj1 / Tex0 | 778028 / 778029 / 778030（仅定位，未读取模型与贴图） |
| MCNK | 256 个唯一地形区块 |
| MCVT | 37,120 个有限高度采样点 |
| 地形范围 | 61.2901–276.962 |
| 世界坐标采样 | (-8949.95, -132.493) |
| 地形高度 | 83.5309（AC 基线出生 Z=83.5312，相差约 0.0003） |
| AreaID | 9 |
| 地形 hole | false |

实际运行：

```powershell
cmake --build build-forever-casc --config Release --target forever_casc_probe forever_wdc5_test forever_terrain_test --parallel 4
ctest --test-dir build-forever-casc -C Release --output-on-failure
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 0 32 48 '-8949.95' '-132.493'
```

探针返回 3（Map.db2 六条加密记录不可用），同时明确输出 `terrain_validated=true` 和 `sample_height=83.5309 areaId=9 terrain_hole=0`。WDC5 和 terrain 两个 CTest 通过，地形 fixture、七项失败输入与采样点计算通过。

本阶段证明目标地图的真实地形文件读取、区块位置、表面高度和引用链条一致。**并未验证液体、WMO/M2 碰撞、寻路、世界服地图加载或游戏登录**；禁止将当前探针视为可进入游戏。下一步进一步核验 AreaTable/种族/职业等数据，完善地图文件格式及必要碰撞和液体处理。
