# P1-M2：真实液体、洞穴与 MAPS v9 产物验证

真实 71619 Azeroth（tile x=32,y=48；root ADT 778027）。

## 真实数据验证

| 项目 | 实际结果 |
|---|---|
| MH2O | 43 个 cell、43 层 |
| 液体类型 | 1240、1288 |
| 原始间接 ID | 20335、20340 |
| 实际材质路由 | MaterialID 130（copy of 1），SoundBank 0，LVF0 |
| 顶点高度及深度字节 | 各 3,483 |
| 实际有水方格 | 1,180 |
| 高精度洞穴 | 2 个 cell，均可无损映射，混合低精度格为 0 |
| 旧 MCLQ | 0 |

## 生成与独立读回

产物：`build-forever-casc/verification/maps/0004832.map`，Git 忽略。不是部署目录。

```powershell
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 0 32 48 '-8949.95' '-132.493' '--map-output' 'build-forever-casc/verification/maps/0004832.map'
python tools/forever-casc/verify_map.py build-forever-casc/verification/maps/0004832.map 32 48 '-8949.95' '-132.493'
```

已验证独立读回实际值：

| 字段 | 验证值 |
|---|---|
| MAPS version / build | 9 / 71619 |
| 大小 | 200,540 字节 |
| V9+V8 高度采样 | 33,025 |
| 位置地形高度 | 83.5309，与原始 ADT 结果一致 |
| AreaID / hole | 9 / false |
| 邻域含洞穴的 cell | 2 |
| 有液体方格 / 类型 | 1180 / 1240,1288 |
| 有效液面高度范围 | 70.2010–143.9602 |

WDC5 和 terrain CTest 通过。只有可读 Map.db2 记录为起点（6 个加密记录未读取），探针如实返回部分状态 3。结构读回精确复现输入样本，但未通过世界服 GridTerrainData 真实加载，未接入现代 LiquidType DB2 运行时，未生成 vmaps/mmaps 或模型碰撞。不能宣称可进入游戏。
