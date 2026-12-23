# P1-V 验证记录：真实 ADT 模型引用和碰撞几何

目标 71619，Azeroth (32,48)：

| 实际数据 | 验证结果 |
| --- | --- |
| obj0 ADT | 778028，785 个 MDDF M2 实例 / 8 个 MODF WMO 实例 |
| 直接模型引用 | 76 个唯一 M2 / 8 个唯一 WMO FileDataID，无旧式名称索引 |
| obj1 ADT | 778029，MDDF/MODF 计数为 0（不代表未解析的其他 LOD 数据为空） |
| M2 样本 | 7549691，30 个 collision vertices、48 triangles，索引全部在顶点范围 |
| WMO root 样本 | 7962574，289 个声明组 / 289 个 GFID |
| WMO group 样本 | 7964530，302 个 vertices、492 triangles、1240 个 BSP triangle references |

真实操作：`forever_casc_probe "C:\wow\World of Warcraft" 1349477 0 32 48 "-8949.95" "-132.493" "--collision-probe"`。
两项 CTest 通过，包括模型放置、M2/WMO 合成 fixture 与坏几何拒绝检查。

只核验实际几何与引用边界，未认定全部模型与组已兼容，未生成 vmaps/mmaps，也未进行世界服模型碰撞测试。

## Raw M2 记录

实际小样本模型 7549691 生成 `build-forever-casc/verification/models/FILE007332FB.xxx`：
VMAP048 744 字节、1 group、30 collision vertices、48 triangles。独立 `verify_vmap_model.py` 读回验证 magic、区段长度、分支计数、索引范围（最大 29）及有限顶点。该文件位于 Git 忽略目录，未安装。两项回归 CTest 通过。下一步使用真实 core TileAssembler 验证输出，不能把 raw 文件单独视作 vmap。
