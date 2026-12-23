# P1-V5：现代 WMO 完整结构及碰撞面清点

## 目标与范围

P1-V4 已完成北郡谷 tile (32,48) 全量 M2，尚余 8 个 MODF WMO 实例/8 种根模型。WMO 具有多 group、室内/室外标记、碰撞材质、液体及内嵌 doodad，不能将渲染网格直接当碰撞网格。本阶段先验证该 tile 的所有根文件与 base group 引用，统计需要导出的几何与附属数据，为下一阶段实际原生 VMAP WMO 转换提供精确范围。不是完整 WMO 输出。

## 结构及数据来源

- 本地 71619 CASC，仅 FileDataID 读入；读取 MOHD 声明 group 数、RootWMOID、flags、doodad 声明数、GFID base group 槽位，以及 GFID 尾部 LOD 槽位数量。不把 LOD 误作 base group。零/重复 base ID 单独报告，不猜测名称。
- `MOGP` 固定头依据现有已验证 68 字节布局：flags(8)、bounds(12..35)、groupLiquid(52)、groupWMOID(56)。读取嵌套及同级 chunk；按实际 MOVI/MOVX 索引宽度验证 MOVT、MOBR 和 MOPY 记录边界。允许只有空几何的合法 group；对不一致 chunk 报错。
- 参照项目现有 `src/tools/vmap4_extractor/wmo.cpp` 的碰撞策略，MOPY 三角形 `(flags & 0x08) || ((flags & 0x20) && !(flags & 0x04)) || material == 255` 判定为候选实体碰撞面，保留原始索引顺序。实际现代旗标语义尚未通过运行验证，不将其直接标定为最终碰撞几何。
- 记录 16/32 位索引、MOPY 候选三角形数、MOBR 引用数、`MLIQ` presence、groupLiquid、`MODR` doodad 引用数；记录 root MODS/MODD/MODI presence，明确需要后续处理的组。既有 skip-unreachable/antiportal 旗标单独统计，不忽略这些 group 的读取结果。

## 开发步骤与验收

1. 扩展现有 WMO reader 的计数结构而不影响既有 M2/collision probe；复用 chunk 解析与边界检查。新增 `--wmo-inventory` 仅本地读取，禁止生成游戏产物。
2. 遍历 obj0、obj1 的 direct FileDataID 根集合；每组读一次；报告根、声明 group、有效 base group、失败 FileDataID 及原因，绝不忽略错误。
3. 增加 C++ fixture 覆盖 MOPY 过滤、材质 255、detail、无几何、错误三角数；既有 CTest 通过。
4. 对真实 tile 运行统计，核验 root/组总数、碰撞候选、液体、doodad；若存在不支持 group，不可声称覆盖完整，下一阶段优先解决具体结构。
5. 实测后写入 `docs/verification/`；后续再实现 WMO raw group、MODF bounds/scale/name-set、跨组液体与 doodad 适配，并由已成功构建的原生 assembler 输出、独立读取及查询验证。

## 首轮实测与现代结构补充

首次清点通过 6 个传统 WMO 根的 26 个 group，但另两个现代根（7556033、7962574）的 301 个 group 均因材质记录数量校验不匹配被拒绝；禁止按旧格式继续装配。对照用户指定参考核心固定提交 [ForeverCore wmo.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp)，现代材质 chunk 为 MPY2：每个三角形两个 uint16（flags、material），非旧 MOPY 的两个 uint8。MOHD 尾部也是两个独立 uint16（flags、numLod），不得合并为单个 flags。

- 根据 [Shauren 的 MPY2 修改](https://github.com/TrinityCore/TrinityCore/commit/f22be111ae) 增加 MPY2 记录，保持 MOPY 兼容并拒绝歧义。分别统计两种布局。
- 参考 [Karrz1 的同步提交](https://github.com/Karrz1/ForeverCore/commit/ff699fb5cf) 的 BSP 思路，在现有 MOBR 索引边界校验基础上统计唯一三角形，区分多叶重复引用，同时记录 MOBN 节点数量。新读回不仅统计旧材质启发式，还需报告 BSP 唯一三角形与两者差异；本阶段不自行决定无 BSP group 的最终碰撞行为。
- 测试 MPY2、MOPY、双材质 chunk 拒绝、重复 BSP 引用去重；实测重新遍历 327 个 base group，只有结构全部通过才标记 inventory complete。

## 实际验收

修正 MPY2 及 MOHD 后 327/327 组通过结构检查；见[实测记录](verification/P1-WMO-INVENTORY.md)。下一阶段先转换无液体、无内嵌 doodad 的单 group WMO 108106 或 108121，验证原生链路。
