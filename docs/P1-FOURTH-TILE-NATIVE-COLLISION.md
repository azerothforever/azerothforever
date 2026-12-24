# P1-D4b 第四图块原生 VMAP 与 MTR2 联合候选查询

## 目标

第四 Map1(39,33) 的闭合 dry raw 已实际验证 544 collision placements/162 unique models/32825 triangles。MTR2 已保留本图块全部114层液体和高分辨率洞位。原生 VMAP 与 MTR2 可同源独立查询静态碰撞和真实起点地形，但该图块的现代 MMAP 尚无可靠适配。本阶段明确只完成 static geometry/terrain 证据，不伪造旧 MAPS，不报告 nav_found=0 作为已运行寻路；返回 nav_status=unavailable。前3个完整局部图块继续保持原语义。

## 数据来源与边界

- build71619, Map1(39,33), WDT782779/root786440/obj786441/786442；新 raw dir_bin SHA256 e72c25f201c417054cb1a7965ad5532112091c8ec279d68f3d3943b7e96e37ed；registry 5f4cf62a2543cabdd14d771e9184722797759a5fd4ab9a8744c194d9df187069。
- 原生 assembler 在新 ignored start-collision-1-39-33-native/vmaps 下生成 162 .vmo + 001.vmtree / 001_39_33.vmtile，逐实例/模型/边界/tree 引用独立核对原 raw、共享107915三实例。只复制同一真实 MTR2 modern-1-39-33.mterrain（205658 B，SHA256 47ae9079417f8ae5c7857112e5bfd641a4e1765df5db80ad7f8077523f8843cd）。源和输出限制64/128MiB、reserve1GiB；全部 ignored，不创建旧 MAPS、MMAP 或降级液层。
- Runtime probe 新固定 --modern-entry-point-1-39-33 模式，复用现代 ReadModernTerrain/SampleModernTerrain/QueryLiquidLayers 与现有原生 StaticMapTree 查询。身份严格匹配；真实候选 race2/8 legacy XYZ(-618.518005,-4251.669922,38.717999)，area363、源 height38.7179、洞 false、覆盖层空。世界坐标到 tile、cell/row/column 用源 ADT 的 float32 公式；不选择或抹去其他液层。VMAP 544 实例，沿既有 10m 静态射线、竖直 line-of-sight 只报告实际结果。
- 独立 Python 验证 exact raw/VMAP/model reuse、MTR2 与源/MLQ2、地形 area/height/hole/coverage 与原生输出一致；明确 nav_status=unavailable, not_entry_authorization=true。拒绝越界、NaN、错误数据目录、不匹配身份；原前3 mode 回归保留。
- 普通/native Release 或必要的 native runtime probe 编译，CASC C++/Python、入口候选和完整 pilot 回归。只提交代码及中文文档，记录真实大小/hash/查询结果。

## 验收

原生 VMAP 的全部544实例与共享模型保持一致，新现代地形的真实开局坐标可查询且源匹配，静态高度和 LoS 如实呈现。完整局部几何仍只有5/8条，第四仅额外一条 terrain/static geometry，尚无现代 MMAP，不得声称入场授权。

## P1-D4b 真实原生联合查询结果

新隔离目录仅包含 MTR2 copy、VMAP、assembler log，未创建 maps/mmaps。原生 assembler 退出0，164 个 VMAP 文件合计 1405905 bytes（162 个模型、tree/tile），独立 raw/native 全部 544 transforms、模型、bounds、tree references、32825 unique triangles 验证通过；共享 WMO 107915 的三个实例保留。MTR2 exact copy 原 SHA256 不变。

| 文件 | bytes | SHA256 |
|---|---:|---|
| 001.vmtree | 11789 | 00c5157d8f9b5342c4c0af81e6a5073de3e2c365d6187a9cdac8c43880e4eb1e |
| 001_39_33.vmtile | 46796 | 81ffad204e544ba0c0b9dc67844fcf04868a17747ba7cf5cf80983926a7a27cc |

真实候选 (-618.518005371,-4251.669921875,38.717998505)，源 terrain38.7179 / area363、hole=false；native MTR2 height38.7179413、area363、hole=false、liquid_layers=0，原生 static ray 无命中、竖直 LoS clear。nav_status=unavailable，not_entry_authorization=true。该条仅 terrain+static evidence，未执行现代 MMAP，不冒充完整几何。独立 source/readback/native 查询、错误目录/NaN/越界拒绝通过，普通/native 构建与 CASC2/2、Python54/54、入口候选1/1；前三 mode 保留。

复验：

```powershell
python -B tools/forever-casc/verify_modern_entry_collision.py
```
