# P1-V7B：WMO 内嵌 M2 定义与真实 DoodadSet 核验

## 目标与范围

本地 71619 Map0 tile (32,48) 剩余五个 WMO 具有内嵌 M2 定义、多组或复杂液体。先明确实际 MODI/MODD/MODS/MODR 的可读数量及有效实例；不将所有 root 定义误作场景实际实例，不提前计算世界坐标或生成假 ID。验证完成后再实现父实例旋转、四元数、比例、稳定 ID 与原生 M2 装配的专项规格。

## 数据结构及数据依赖

- MOHD 声明 `nDoodadDefs`、`nDoodadSets`；MODS 每条 32 字节，start/count 在 20/24 字节；验证定义区间。MODD 每条 40 字节（24 位索引、8 位 flags、xyz、xyzw 四元数、float scale、color）。必须有限、scale>0、四元数接近单位长度；不擅自改写。
- MODI 每条 uint32 FileDataID。MODD 索引须在实际 MODI 范围；不解析传统路径 MODN，不猜测零 FileDataID。未选用定义中的零值可计数，实际选中的零或不可读模型明确失败。
- MODR 每条 uint16 指向 root MODD，解析所有 base group，核验索引范围并合并去重。按原生 `Doodad::ExtractSet`，取 MODF.DoodadSet 指定 set 与实际 group 引用的交集；不可达和 antiportal flags 组单独排除并计数（基于 flags，未来再核验 group name）。
- 对选中的 M2 FileDataID 本地 CASC 严格读取，复用已经实测的 ReadM2Collision。零碰撞是单独可验证状态；不同实例引用同一模型时仅解析一次。统计选中定义数、不同模型数、碰撞实例、无碰撞实例和失败 ID，不生成游戏资源。

## 验收和风险

1. 新 `--wmo-doodad-inventory` 只读，输出 root、MODF instance ID/doodad set、定义/组引用/实际有效实例统计；实际组引用大于定义时拒绝。
2. CTest fixture：MODI→MODD→MODS 选择、MODR 重复索引去重、坏 set/索引、无效四元数与 scale。真实 8 根模型均能报告，所有有内嵌定义的 root 完整验证才能称 inventory complete。
3. 选中实例的 M2 都核验几何类别；无法读取、标志或格式有歧义须记录，禁止使用假模型替代；本阶段不声明内嵌 M2 原生装配成功。
4. 实测后更新 docs/verification、DEVELOPMENT，再设计局部→父 WMO→旧核心世界坐标变换、比例、唯一 ID 和原生装配。大模型及混合 tile 的覆盖单独验收。

参考当前项目 `src/tools/vmap4_extractor/model.cpp` / `wmo.h` 中的 Doodad::ExtractSet，以及用户指定 [ForeverCore 固定文件](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp) 的 FileDataID 读取机制。

## 现代 DoodadSet 修正规则

进一步核对用户指定的[固定参考 model.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/model.cpp) 的 ExtractSet，现代 client 总是启用 set 0；当 MODF.DoodadSet 非零时，再合并该 set。旧项目只选择 MODF 指定 set 的行为不足。将选择规则修订为 `references ∩ (set[0] ∪ set[MODF.DoodadSet])`，保持唯一 MODD index；对越界 set 明确失败，不静默选择替代。添加 set 0 + 非零 set 并集及重复引用测试后再做实际验收。

## 实测 MOHD 与 MODD 数量差异

首轮两种现代根的严格声明数相等检查失败：root 7556033 MOHD 声明 171，MODD=6000 字节（150 条 40 字节记录），MODI=684 字节（171 个 ID）；root 7962574 MOHD 声明 6751，MODD=244240 字节（6106 条），MODI=27004 字节（6751 个 ID）。MODS 两者均 32 字节，声明 1 set。本地实测证明不能将 MOHD 声明简单当作实际 MODD 数。参考[固定 ForeverCore wmo.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp) 的实际 chunk 长度读取。

仅对实测这种情形放宽：MODD 长度仍需严格整除 40，实际数少于声明且 MODI 个数等于声明时，按实际 MODD 数校验 MODS 范围及每个 MODR 索引；所有实际选中模型仍必须本地成功读取。如果其余不变量失败则拒绝，不补充占位记录。日志显式报告声明与实际数。旧根不受影响；实际 set 1 与 set 0 合并已证实 root 111538 从 31 增至 122 个选中定义。

## 实验验收

实际 MODD 数与 MODI 规则验证后 8/8 root 的选中定义 6,430 个、328 种 M2 均核验；其中 4,007 个有碰撞。见[实测记录](verification/P1-WMO-DOODADS.md)。
