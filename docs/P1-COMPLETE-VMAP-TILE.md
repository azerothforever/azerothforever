# P1-V8：真实完整测试图块 VMAP 合并与唯一实例登记

## 范围及前置证据

Map 0 tile (32,48)，本地 WoW Forever 1.60.1.71619，P1-V4 与 P1-V7F2B 已逐一原生验证全部顶层 M2、8 个 WMO 根及其内嵌 M2。当前目标先把实际验证文件统一成一个原生 tile：454 顶层碰撞 M2、8 父 WMO、4,007 内嵌碰撞 M2，共 4,469 实例，311 个有效 WMO group、1,037,638 个 WMO 唯一 BSP 三角形。完整指已验证这个 tile 中的碰撞源，并非全地图、客户端兼容或游戏服运行。

## 设计

- 复用现有混合 dir_bin 解析及模型 verifier。固定真实验证输入（相对于 `build-forever-casc/verification`）：`m2-tile`、`wmo-single`（2 父）、`wmo-liquid`、`wmo-combined`、`wmo-multigroup`、`wmo-root-111538`、`wmo-root-7556033-retry`、`wmo-complex`。逐一验证 tile、原始实例数量、父 ID、合法 transform、模型引用集合；每个有内嵌定义的目录只允许一个明确父 WMO，子隔离 ID 高位以下为实际 MODD index。不借用失败实验目录。
- 基础实例身份保留原始 MDDF/WMO ID，但首先核验八父与 454 顶层 ID 唯一；发现冲突时明确拒绝并核验来源。内嵌实例记录唯一 `(parent UniqueId, MODD index)`，按 key 排序从 0x80000000 递增分配，跳过所有已占用 ID，不改变位置/角度/比例和来源模型。保存隔离 `registry.json` 对应关系，可确定性重现；这是 tile 局部登记，不是跨 tile 全局 ID 解法。
- 文件名以实际 FileDataID 一致，重复 raw 模型必须逐字节相同；如不一致或 M2/WMO 类型冲突则拒绝。每个模型只复制一次，最终 dir_bin 以统一登记 ID 序列化原实际字段。只允许创建 repo 的 ignored `build-forever-casc/verification` 直接子目录，不覆盖现有文件，不修改原始产物；验证全部源后再写出。复用 Python 标准库实现一次性可重现整合，不引进依赖或虚构中间数据。
- 使用已构建原生 vmap4_assembler 生成统一 tile，复用 `verify_vmap_mixed.py` 精确核验全部模型/组、真实液体、tree references、变换和 bounds。下一阶段使用 native VMAP 运行时读取/LoS/高度验证，随后地图全量 registry、数据与 mmap 和协议适配。

## 验收

1. 对 ID registry、重复模型冲突、真实父 ID 和非覆盖路径保留 runnable 精简测试。模拟内嵌 index 重复于不同父仍分配不同 ID；同一父同一 index 重复拒绝。
2. 对本地实际源产物逐字节模型去重和 4,469 原生实例统一输出，保留八父 ID 和顶层 ID，验证 4,007 子 ID 可逆对应且无重复；记录实际唯一模型数量、合并文件大小。
3. 实际 native assembler 成功、独立 mixed verifier 通过，父 WMO 组数与三角形符合上述实测合计；保留三份 WMO 液体（108104 及 complex root 的两个）并读回所有 native 几何。现有原生与独立测试继续通过。
4. 结果文档写 `docs/verification`，提交代码及文档，正常推送 `origin/main`；游戏派生文件及 registry 永远留在 ignored verification 目录。网络中断保留提交并后续补推。

## 实际验收

4,469 实例、230 去重模型、311 WMO group、三份 liquid 全部原生装配与独立精确读回，详见[实测](verification/P1-COMPLETE-VMAP-TILE.md)。
