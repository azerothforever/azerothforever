# P1-V7F1：含实际 MODD flags 与 MPY2 的干燥多组 WMO

## 范围

继续处理 111538（12 base groups，21,242 BSP 三角形、兼容 MOPY；set 0+1 共 122 定义，76 碰撞、46 无碰撞），以及 7556033（12 base groups、30,119 BSP 三角形、现代 MPY2；150 实际选中定义，80 碰撞、70 无碰撞）。两者已从本地核验无液体、无 skip flags，尚未原生装配。独立 per-root 样本 ID，仍不合并全 tile，最后复杂 root 7962574 单独处理。

## 实现

- 复用 native P1-V7E 多 group root serializer、全组真实 BSP replay、精确 native 模型 decoder、G3D parent-child transform、实际选中实例分类。不新增通用抽象，参数化已经实测的样本根及严格期望数。
- 现代 WMO MODD 高 8 位 flags 保留并记录。依据 [wowlib 原生格式文档](https://skarndev.github.io/wowlib/python/wmo/root-chunks/)（AcceptProjTex、InteriorLighting）及 [固定 ForeverCore model.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/model.cpp) 原生实例逻辑，只允许已知渲染/光照 bits 0x1/0x2，它们不改变已验证的碰撞几何与数学变换；实际输出 flag mask。如任何其它位出现，先拒绝并记录确切旗标，不猜测。父 WMO 非单位比例仍拒绝。
- 新 native-only CLI `--wmo-dry-root-output <empty-directory> <FileDataID>`，仅支持上述两根；两个 WMO 分别使用空目录并分别原生装配，保留真实 parent UniqueId，子隔离 ID 与原始 tile ID 冲突检查。旧 `--wmo-multigroup-output` 行为不变。

## 验收

1. native 和 standalone CTest 2/2，额外 fixture 验证已知光照 flags 不影响变换及未知 flags 拒绝。
2. 111538 原生输出 77 实例/12 组，7556033 原生输出 81 实例/12 组，实际旗标、所有真实模型/变换、每个 native group mesh、BIH 和模型集合独立核验。若 root 或实际 flags 超出规格则保留实测失败原因，不宣称通过。
3. 之前 dry/wet WMO、多组 raw/程序集和独立 M2 产物回归。原生输出真实客户端数据不进 Git；完成后按既定规则提交并推送。
4. 后续单独设计 7962574 的 289 组、复杂 liquids、skip groups、3,785 个碰撞子实例与完整 tile ID registry。

## 实测旗标差异及限定处理

111538 的实际选中定义 flags mask=0x2，已生成 77 实例/18 模型并原生验证。7556033 所有 150 条实际定义 flags mask=0x10，初次被严格未知位检查拒绝。该位的确切语义尚未建立，不能称为光照位或通用标志。固定 [ForeverCore `Doodad::ExtractSet`](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/model.cpp) 本身对被选中定义不使用 MODD 高位作为碰撞过滤，而以实际 M2 是否存在 bounding mesh 决定，随后应用原始 quaternion/scale。因此本阶段仅为实测 7556033 parent 采用参考核心同样的原始碰撞几何选择及变换，明确保留、记录 0x10，不改变其它 parent 的未知位严格拒绝条件。仍要求 150 实际选中定义中 80 碰撞、70 零碰撞及原生模型读回，不能声称 0x10 游戏运行语义已验证。

## 实际验收

两根均已成功原生装配，合计 24 个组、156 个碰撞子实例及两父 WMO；详见[实测记录](verification/P1-WMO-MODERN-DRY.md)。
