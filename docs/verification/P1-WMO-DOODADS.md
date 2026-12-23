# P1-V7B：真实 WMO 内嵌 M2 清点

本地 71619 zhCN，Map 0 tile (32,48)。Release 编译及 CTest 2/2 通过，覆盖 MODI/MODD/MODS、MODR 重复选择、坏索引/set/scale、现代常驻 set 0 与非零 set 合并、实际 MODD 数小于 MOHD 声明。两种现代根首次被严格计数拒绝，后经实际 chunk 长度验证并严格约束引用范围，全部通过。

| FileDataID | MODF ID | set | MOHD 声明 | MODD 实际 | 选中定义 | 不同 M2 | 有碰撞 | 无碰撞 |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 7962574 | 10047 | 0 | 6751 | 6106 | 6069 | 307 | 3785 | 2284 |
| 107202 | 10228 | 0 | 2 | 2 | 2 | 1 | 2 | 0 |
| 7556033 | 10286 | 0 | 171 | 150 | 150 | 15 | 80 | 70 |
| 108121 | 10463 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| 108104 | 10544 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| 108106 | 12750 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| 111538 | 71446 | 1 | 122 | 122 | 122 | 28 | 76 | 46 |
| 110750 | 71448 | 0 | 87 | 87 | 87 | 23 | 64 | 23 |
| 合计 | | | 7133 | 6467 | 6430 | 328（跨根去重） | 4007 | 2423 |

真实 group references（排除 skip flags 前）6,731，44 条因已知不可达/antiportal flags 排除；其余引用按实际 MODD index 去重与 set 交集，不作额外补齐。Root 111538 实际选择 set 1 + set 0 后为 122 而非单独 set 1 的 31。328 种选中 M2 均从本地 CASC 读全并验证实际碰撞索引；4,007 个实例有碰撞，2,423 个实例确认零碰撞。未进行父 WMO 和子 M2 的世界变换或 game runtime 查询。

## 复现

```powershell
& .\build-forever-casc\Release\forever_casc_probe.exe 'C:\wow\World of Warcraft' `
  1349477 0 32 48 -8949.95 -132.493 --wmo-doodad-inventory
```

日志 `embedded_inventory_complete=1 roots=8 selected=6430 unique_models=328 collision_instances=4007 collision_free_instances=2423 complete_vmap=false`，退出 3 仍是独立 Map.db2 加密尾部。嵌入模型数据未输出，也未写入 Git。

源机制：[Shauren 的额外 doodad set](https://github.com/TrinityCore/TrinityCore/commit/20aeb63026)，[FileDataID 支持](https://github.com/TrinityCore/TrinityCore/commit/25819ea926)，[固定 ForeverCore model.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/model.cpp)。上述数字为实际 71619 本地数据证据，不是从参考项目复制。

下一步先以 107202 的 2 个真实内嵌碰撞 M2（同一模型）建立 MODF 父变换与 MODD quaternion/scale 的 G3D 对照、稳定 ID 与隔离原生装配；再扩展多组和完整 tile。
