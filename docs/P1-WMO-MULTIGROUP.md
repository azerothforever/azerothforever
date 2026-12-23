# P1-V7E：真实多 group WMO 与内嵌 M2 原生装配

## 目标与边界

选择已核验 WMO root 110750（MODF UniqueId 71448，10 base groups，无 liquid/skip flags，19,533 顶点、22,550 BSP 三角形）。87 个实际选中内嵌 M2，23 种不同模型，64 有碰撞、23 无碰撞，所有定义 flags=0。先将完整 root 的多 group 几何与其真实内嵌碰撞实例组合输出并原生装配，不合并其他 root，仍限定一个 parent 的隔离 ID。

## 架构与依赖

- 泛化 P1-V6/V7A/V7D 的 raw group serializer：读取完整 base GFID 列表，核验数量、唯一 FileDataID。逐 group 验证 actual BSP、MOPY/MPY2、bounds、索引；保留 root ID、各 group ID/flags、原始 bounds，按 base group 顺序输出。首个多 group 样本无液体且不含 skip flag，不擅自处理现代拆组关联；复用已证实单组 API 为通用 exporter 的一组包装。
- raw VMAP048 root header 的 vertex count 为所有实际 group 计数之和，group count 为实际写入数量；禁止遗漏组或写出 LOD 重复组。所有 group 原始 16 位索引，native assembler 原生生成多组 BIH。
- 以之前选择规则核验所有实际 MODR/MODS，M2 按不同 FileDataID 一次读取并分类；零碰撞模型记录为排除而非错误。仅 64 个实际碰撞实例做 G3D 变换及原生 M2 输出，保持原始父 WMO instance ID，隔离子 ID `0x80000000 + MODD index`，检查 tile 内不与其他 ID 冲突。父比例单位、子 flags 0 的现有严格条件保持；其他情况真实调查后再扩展。
- 新 `--wmo-multigroup-output` 只验证 110750/71448。实现多组独立 verifier，以实际 raw group 数遍历，每一组精确比对 native root、group header、顶点、索引、LIQU 和 BIH 边界；M2 单组仍严格，之前混合及干/湿模型皆回归。

## 验收

1. synthetic 双组 raw fixture（总顶点、真实组数、缺组拒绝），native/standalone CTest 各 2/2。
2. 真实 110750 的 10 个 group 合计 22,550 BSP 三角形、19,533 顶点；87 个内嵌选中定义=64 碰撞实例+23 零碰撞。输出父 WMO 1、子 M2 64 个实际实例；独立核验 65 个原生实例及时模型数。
3. 原生 assembler 成功装配，native verifier 精确对每个 WMO group 和模型几何、全部真实变换、树引用及模型集合读回。此前 m2-tile、wmo-single、wmo-liquid、wmo-combined 等样本回归通过。
4. 后续按剩余 3 root 实际 flags、液体、拆组结构逐项扩展，最终完整 tile 与 Runtime query；不提交派生资产，不虚称整体兼容。

## 实际验收

实际 110750 的 10 个 group、22,550 个唯一 BSP 三角形及 64 个有碰撞内嵌实例通过原生装配和逐组比对；详见[实测记录](verification/P1-WMO-MULTIGROUP.md)。
